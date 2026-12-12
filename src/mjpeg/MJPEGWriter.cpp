
#include "mjpeg/MJPEGWriter.h"

#include <fstream>
#include <sstream>
#include <algorithm>
#include <vector>

// Send all bytes, handling partial sends.
static int send_all(SOCKET sock, const char *buffer, int len)
{
    int total = 0;

    while (total < len)
    {
        int n = send(sock, buffer + total, len - total, 0);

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

    while (isOpened())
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
            if (!isOpened())
                break;

            continue;
        }

        pthread_mutex_lock(&mutex_cout);
        cout << "new client " << client << endl;
        pthread_mutex_unlock(&mutex_cout);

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

        pthread_mutex_lock(&mutex_client);

        if (send_all(client, header.c_str(), header_size) < 0)
        {
            CLOSE_SOCKET(client);
        }
        else
        {
            clients.push_back(client);
        }

        pthread_mutex_unlock(&mutex_client);
    }
}

void MJPEGWriter::Writer()
{
    const int milis2wait = 16666;

    while (isOpened())
    {
        std::vector<SOCKET> clientSnapshot;

        pthread_mutex_lock(&mutex_client);
        clientSnapshot = clients;
        pthread_mutex_unlock(&mutex_client);

        if (clientSnapshot.empty())
        {
            socket_sleep_us(milis2wait);
            continue;
        }

        Mat frame;

        pthread_mutex_lock(&mutex_writer);

        if (!lastFrame.empty())
            frame = lastFrame.clone();

        pthread_mutex_unlock(&mutex_writer);

        if (frame.empty())
        {
            socket_sleep_us(milis2wait);
            continue;
        }

        std::vector<uchar> outbuf;

        std::vector<int> params;
        params.push_back(cv::IMWRITE_JPEG_QUALITY);
        params.push_back(quality);

        if (!imencode(".jpg", frame, outbuf, params))
        {
            socket_sleep_us(milis2wait);
            continue;
        }

        int outlen = (int)outbuf.size();

        pthread_t threads[NUM_CONNECTIONS];

        std::vector<clientPayload *> payloads;

        int count = 0;

        for (SOCKET client : clientSnapshot)
        {
            if (count >= NUM_CONNECTIONS)
                break;

            clientPayload *cp = new clientPayload{
                this,
                {outbuf.data(), outlen, client}};

            payloads.push_back(cp);

            if (pthread_create(
                    &threads[count],
                    NULL,
                    &MJPEGWriter::clientWrite_Helper,
                    cp) == 0)
            {
                count++;
            }
            else
            {
                delete cp;
                payloads.pop_back();
            }
        }

        for (int i = 0; i < count; i++)
        {
            pthread_join(threads[i], NULL);
            delete payloads[i];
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
        cerr << "kill client " << cf.client << endl;

        auto it = std::find(
            clients.begin(),
            clients.end(),
            cf.client);

        if (it != clients.end())
        {
            clients.erase(it);
            SHUTDOWN_SOCKET(cf.client);
            CLOSE_SOCKET(cf.client);
        }
    }

    pthread_mutex_unlock(&mutex_client);
}
