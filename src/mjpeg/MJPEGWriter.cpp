
#include "mjpeg/MJPEGWriter.h"

#include <fstream>
#include <sstream>
#include <algorithm>
#include <chrono>
#include <vector>

// Send all bytes, handling partial sends.
static int send_all(SOCKET sock, const char *buffer, int len)
{
    int total = 0;

    while (total < len)
    {
        int n = send(sock, buffer + total, len - total, SEND_FLAGS);

        if (n <= 0)
            return -1;

        total += n;
    }

    return total;
}

// Read available HTTP request headers without consuming them.
static int peek_request(SOCKET sock, char *buffer, int size)
{
    if (size <= 1)
        return -1;

    int n = recv(sock, buffer, size - 1, MSG_PEEK);

    if (n > 0)
        buffer[n] = '\0';
    else
        buffer[0] = '\0';

    return n;
}

void MJPEGWriter::Listener()
{
    std::string header;

    header += "HTTP/1.0 200 OK\r\n";
    header += "Cache-Control: no-cache\r\n";
    header += "Pragma: no-cache\r\n";
    header += "Connection: close\r\n";
    header += "Access-Control-Allow-Origin: *\r\n";
    header += "Content-Type: multipart/x-mixed-replace; boundary=mjpegstream\r\n\r\n";

    const int header_size = (int)header.size();

    while (running)
    {
        fd_set rread;
        FD_ZERO(&rread);
        FD_SET(sock, &rread);

        struct timeval to;
        to.tv_sec = 0;
        to.tv_usec = timeout;

        int sel = socket_select(sock, &rread, &to);

        if (sel < 0)
        {
            break;
        }

        if (sel == 0)
            continue;

        if (!FD_ISSET(sock, &rread))
            continue;

        SOCKADDR_IN address = {};
        socket_len_t addrlen = sizeof(address);

        SOCKET client = accept(
            sock,
            (SOCKADDR *)&address,
            &addrlen);

        if (client == INVALID_SOCKET)
        {
            if (!running)
                break;

            continue;
        }

        pthread_mutex_lock(&mutex_cout);
        logger->trace("new client {}", client);
        pthread_mutex_unlock(&mutex_cout);

        // Bound both a stalled request and a slow stream receiver during shutdown.
#ifdef _WIN32
        DWORD sendTimeout = 200;
#else
        timeval sendTimeout{0, 200000};
#endif
        if (setsockopt(client, SOL_SOCKET, SO_SNDTIMEO,
                       reinterpret_cast<const char *>(&sendTimeout), sizeof(sendTimeout)) == SOCKET_ERROR)
        {
            CLOSE_SOCKET(client);
            continue;
        }
        int ready = 0;
        while (running && ready == 0)
        {
            fd_set requestReady;
            FD_ZERO(&requestReady);
            FD_SET(client, &requestReady);
            timeval requestTimeout{0, 200000};
            ready = socket_select(client, &requestReady, &requestTimeout);
        }
        if (ready <= 0 || !running)
        {
            CLOSE_SOCKET(client);
            continue;
        }

        char headers[4096];

        int readBytes = peek_request(
            client,
            headers,
            sizeof(headers));

        if (readBytes <= 0)
        {
            CLOSE_SOCKET(client);
            continue;
        }

        std::istringstream request(headers);
        std::string method;
        std::string path;
        std::string version;
        request >> method >> path >> version;
        const size_t queryIndex = path.find('?');
        if (queryIndex != std::string::npos)
            path.resize(queryIndex);
        const std::string cameraId = path.size() > 1 && path.front() == '/'
                                         ? path.substr(1)
                                         : std::string{};

        pthread_mutex_lock(&mutex_client);

        pthread_mutex_lock(&mutex_writer);
        const bool knownCamera = cameraNames.find(cameraId) != cameraNames.end();
        pthread_mutex_unlock(&mutex_writer);

        if (method != "GET" || !knownCamera)
        {
            static constexpr char notFound[] = "HTTP/1.0 404 Not Found\r\nConnection: close\r\nContent-Length: 0\r\n\r\n";
            send_all(client, notFound, static_cast<int>(sizeof(notFound) - 1));
            CLOSE_SOCKET(client);
        }
        else if (send_all(client, header.c_str(), header_size) < 0)
        {
            CLOSE_SOCKET(client);
        }
        else
        {
            clients.push_back(client);
            clientCameraIds[client] = cameraId;
        }

        pthread_mutex_unlock(&mutex_client);
    }
}

void MJPEGWriter::Writer()
{
    const int milis2wait = 1000;
    auto lastDisconnected = std::chrono::steady_clock::now();

    while (running)
    {
        std::unordered_map<std::string, std::vector<SOCKET>> clientsByCamera;
        pthread_mutex_lock(&mutex_client);
        for (const SOCKET client : clients)
        {
            const auto camera = clientCameraIds.find(client);
            if (camera != clientCameraIds.end())
                clientsByCamera[camera->second].push_back(client);
        }
        pthread_mutex_unlock(&mutex_client);

        if (clientsByCamera.empty())
        {
            socket_sleep_us(milis2wait);
            continue;
        }

        int totalClients = 0;
        const auto now = std::chrono::steady_clock::now();
        const bool repeatDisconnected = now - lastDisconnected >= std::chrono::seconds(1);
        if (repeatDisconnected)
            lastDisconnected = now;
        for (const auto &[cameraId, cameraClients] : clientsByCamera)
        {
            Mat frame;
            uint64_t version = 0;
            bool disconnected = false;
            pthread_mutex_lock(&mutex_writer);
            const auto currentFrame = lastFrames.find(cameraId);
            if (currentFrame != lastFrames.end())
                frame = currentFrame->second.clone();
            if (frameVersions.contains(cameraId))
                version = frameVersions[cameraId];
            if (disconnectedFrames.contains(cameraId))
                disconnected = disconnectedFrames[cameraId];
            pthread_mutex_unlock(&mutex_writer);
            if (frame.empty())
                continue;
            std::vector<SOCKET> recipients;
            pthread_mutex_lock(&mutex_client);
            for (const auto client : cameraClients)
                if (clientFrameVersions[client] != version || (disconnected && repeatDisconnected))
                {
                    clientFrameVersions[client] = version;
                    recipients.push_back(client);
                }
            pthread_mutex_unlock(&mutex_client);
            if (recipients.empty())
                continue;

            std::vector<uchar> outbuf;
            const std::vector<int> params{cv::IMWRITE_JPEG_QUALITY, quality};
            if (!imencode(".jpg", frame, outbuf, params))
                continue;

            pthread_t threads[NUM_CONNECTIONS];
            std::vector<clientPayload *> payloads;
            int count = 0;

            for (SOCKET client : recipients)
            {
                if (totalClients >= NUM_CONNECTIONS)
                    break;

                clientPayload *payload = new clientPayload{
                    this,
                    {outbuf.data(), static_cast<int>(outbuf.size()), client, cameraId}};
                payloads.push_back(payload);

                if (pthread_create(
                        &threads[count],
                        NULL,
                        &MJPEGWriter::clientWrite_Helper,
                        payload) == 0)
                {
                    ++count;
                    ++totalClients;
                }
                else
                {
                    delete payload;
                    payloads.pop_back();
                }
            }

            for (int index = 0; index < count; ++index)
            {
                pthread_join(threads[index], NULL);
                delete payloads[index];
            }
        }

        socket_sleep_us(milis2wait);
    }
}

void MJPEGWriter::ClientWrite(clientFrame &cf)
{
    stringstream head;

    head << "--mjpegstream\r\n"
         << "Content-Type: image/jpeg\r\n"
         << "Content-Length: " << cf.outlen
         << "\r\n\r\n";

    string string_head = head.str();

    pthread_mutex_lock(&mutex_client);

    if (!running)
    {
        pthread_mutex_unlock(&mutex_client);
        return;
    }

    bool failed = false;

    if (send_all(cf.client, string_head.c_str(),
                 (int)string_head.size()) < 0)
    {
        failed = true;
    }

    if (!failed)
    {
        if (send_all(cf.client,
                     (const char *)cf.outbuf,
                     cf.outlen) < 0)
        {
            failed = true;
        }
    }

    if (failed)
    {
        logger->trace("kill client {}", cf.client);

        auto it = std::find(
            clients.begin(),
            clients.end(),
            cf.client);

        if (it != clients.end())
        {
            clients.erase(it);
            clientCameraIds.erase(cf.client);
            clientFrameVersions.erase(cf.client);
            SHUTDOWN_SOCKET(cf.client);
            CLOSE_SOCKET(cf.client);
        }
    }

    pthread_mutex_unlock(&mutex_client);
}
