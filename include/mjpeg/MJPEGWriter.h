
#pragma once

#include "logger.h"

#ifdef _WIN32

// Windows / MinGW-w64
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <pthread.h>

#define PORT unsigned short
#define HOSTENT struct hostent
#define SOCKADDR struct sockaddr
#define SOCKADDR_IN struct sockaddr_in
#define ADDRPOINTER unsigned int *

#define TIMEOUT_M 200000
#define NUM_CONNECTIONS 64

// Winsock SOCKET is pointer-sized.
#ifndef INVALID_SOCKET
#define INVALID_SOCKET ((SOCKET)(~0))
#endif

#ifndef SOCKET_ERROR
#define SOCKET_ERROR (-1)
#endif

// Do not redefine SOCKET: Winsock already defines it.

#define CLOSE_SOCKET(s) closesocket(s)
#define SHUTDOWN_SOCKET(s) shutdown(s, SD_BOTH)

// MSG_NOSIGNAL is not available on Windows.
#define SEND_FLAGS 0

#define SOCKET_INIT() []() -> bool { \
        WSADATA wsaData; \
        return WSAStartup(MAKEWORD(2, 2), &wsaData) == 0; }()

#define SOCKET_CLEANUP() WSACleanup()

#else

// Linux / POSIX
#include <unistd.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/signal.h>
#include <netdb.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <pthread.h>

#define PORT unsigned short
#define SOCKET int
#define HOSTENT struct hostent
#define SOCKADDR struct sockaddr
#define SOCKADDR_IN struct sockaddr_in
#define ADDRPOINTER unsigned int *

#define INVALID_SOCKET (-1)
#define SOCKET_ERROR (-1)

#define TIMEOUT_M 200000
#define NUM_CONNECTIONS 64

#define CLOSE_SOCKET(s) close(s)
#define SHUTDOWN_SOCKET(s) shutdown(s, SHUT_RDWR)

#ifdef MSG_NOSIGNAL
#define SEND_FLAGS MSG_NOSIGNAL
#else
#define SEND_FLAGS 0
#endif

#define SOCKET_INIT() true
#define SOCKET_CLEANUP() ((void)0)

#endif

#include <iostream>
#include <atomic>
#include <map>
#include <stdio.h>
#include <string.h>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifdef _WIN32

typedef int socket_len_t;

inline void socket_sleep_us(unsigned int us)
{
    Sleep((us + 999) / 1000);
}

inline int socket_select(SOCKET s, fd_set *r,
                         struct timeval *tv)
{
    (void)s;
    return select(0, r, NULL, NULL, tv);
}

#else

typedef socklen_t socket_len_t;

inline void socket_sleep_us(unsigned int us)
{
    usleep(us);
}

inline int socket_select(SOCKET s, fd_set *r,
                         struct timeval *tv)
{
    return select(s + 1, r, NULL, NULL, tv);
}

#endif

#include "opencv2/opencv.hpp"

using namespace cv;
using namespace std;

struct clientFrame
{
    uchar *outbuf;
    int outlen;
    SOCKET client;
    std::string cameraId;
};

struct clientPayload
{
    void *context;
    clientFrame cf;
};

class MJPEGWriter
{
    SOCKET sock;
    fd_set master;
    int timeout;
    int quality;

    std::vector<SOCKET> clients;
    std::unordered_map<SOCKET, std::string> clientCameraIds;

    pthread_t thread_listen, thread_write;
    std::atomic_bool running{false};
    bool listenerStarted = false;
    bool writerStarted = false;

    pthread_mutex_t mutex_client = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_t mutex_cout = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_t mutex_writer = PTHREAD_MUTEX_INITIALIZER;

    std::unordered_map<std::string, Mat> lastFrames;
    std::unordered_map<std::string, std::string> cameraNames;
    int port;

    bool winsock_initialized = false;

    int _write(SOCKET socket, const char *s, int len)
    {
        if (len < 0)
            return SOCKET_ERROR;

        int total = 0;

        while (total < len)
        {
            int n = ::send(
                socket,
                s + total,
                len - total,
                SEND_FLAGS);

            if (n <= 0)
                return SOCKET_ERROR;

            total += n;
        }

        return total;
    }

    int _read(SOCKET socket, char *buffer)
    {
        int result = recv(socket, buffer, 4096, MSG_PEEK);

        if (result <= 0)
            return result;

        return result;
    }

    static void *listen_Helper(void *context)
    {
        ((MJPEGWriter *)context)->Listener();
        return NULL;
    }

    static void *writer_Helper(void *context)
    {
        ((MJPEGWriter *)context)->Writer();
        return NULL;
    }

    static void *clientWrite_Helper(void *payload)
    {
        void *ctx = ((clientPayload *)payload)->context;
        clientFrame cf = ((clientPayload *)payload)->cf;

        ((MJPEGWriter *)ctx)->ClientWrite(cf);

        return NULL;
    }

public:
    MJPEGWriter(int port = 0)
        : sock(INVALID_SOCKET),
          timeout(TIMEOUT_M),
          quality(40),
          port(port)
    {
        FD_ZERO(&master);

#ifdef _WIN32
        logger->debug("Initializing Winsock");
        winsock_initialized = SOCKET_INIT();
        if (!winsock_initialized)
            logger->error("WSAStartup failed!");
#else
        logger->debug("Ignoring SIGPIPE signals");
        signal(SIGPIPE, SIG_IGN);
#endif
    }

    ~MJPEGWriter()
    {
        stop();

#ifdef _WIN32
        if (winsock_initialized)
            SOCKET_CLEANUP();
#endif
    }

    bool release()
    {
        if (sock != INVALID_SOCKET)
        {
            SHUTDOWN_SOCKET(sock);
            CLOSE_SOCKET(sock);
            FD_CLR(sock, &master);
            sock = INVALID_SOCKET;
        }

        return false;
    }

    bool open()
    {
        if (sock != INVALID_SOCKET)
            return true;

#ifdef _WIN32
        if (!winsock_initialized)
        {
            logger->error("Winsock not initialized!");
            return false;
        }
#endif

        logger->debug("Creating socket");
        sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

        if (sock == INVALID_SOCKET)
        {
            logger->error("socket creation failed!");
            return release();
        }

        SOCKADDR_IN address = {};

        address.sin_addr.s_addr = htonl(INADDR_ANY);
        address.sin_family = AF_INET;
        address.sin_port = htons(port);

        logger->debug("Binding socket to port {}", port);
        if (::bind(sock, (SOCKADDR *)&address,
                   sizeof(SOCKADDR_IN)) == SOCKET_ERROR)
        {
            logger->error("couldn't bind socket to port {}!", port);

            return release();
        }

        logger->debug("Listening with {} max connections", NUM_CONNECTIONS);
        if (listen(sock, NUM_CONNECTIONS) == SOCKET_ERROR)
        {
            logger->error("couldn't listen on port {}!", port);

            return release();
        }

        logger->debug("Socket opened and listening on port {}", port);
        FD_SET(sock, &master);

        return true;
    }

    bool isOpened()
    {
        return sock != INVALID_SOCKET;
    }

    void start()
    {
        if (running)
            return;
        if (!open())
            return;

        running = true;
        logger->debug("Starting listen thread");
        if (pthread_create(&thread_listen, NULL,
                           listen_Helper, this) != 0)
        {
            logger->error("couldn't create listen thread!");
            running = false;
            release();
            return;
        }
        listenerStarted = true;

        logger->debug("Starting write thread");
        if (pthread_create(&thread_write, NULL,
                           writer_Helper, this) != 0)
        {
            logger->error("couldn't create write thread!");
            running = false;
            pthread_join(thread_listen, NULL);
            listenerStarted = false;
            release();
            return;
        }
        writerStarted = true;
    }

    void stop()
    {
        running = false;
        if (listenerStarted)
        {
            pthread_join(thread_listen, NULL);
            listenerStarted = false;
        }
        if (writerStarted)
        {
            pthread_join(thread_write, NULL);
            writerStarted = false;
        }
        pthread_mutex_lock(&mutex_client);
        for (SOCKET client : clients)
        {
            SHUTDOWN_SOCKET(client);
            CLOSE_SOCKET(client);
        }
        clients.clear();
        clientCameraIds.clear();
        pthread_mutex_unlock(&mutex_client);
        release();
    }

    void registerCamera(const std::string &cameraId, const std::string &cameraName)
    {
        pthread_mutex_lock(&mutex_writer);
        cameraNames[cameraId] = cameraName;
        if (lastFrames.find(cameraId) == lastFrames.end())
            lastFrames[cameraId] = createDisconnectedFrame(cameraId, cameraName);
        pthread_mutex_unlock(&mutex_writer);
    }

    void unregisterCamera(const std::string &cameraId)
    {
        pthread_mutex_lock(&mutex_client);
        for (auto client = clients.begin(); client != clients.end();)
        {
            const auto mapped = clientCameraIds.find(*client);
            if (mapped != clientCameraIds.end() && mapped->second == cameraId)
            {
                SHUTDOWN_SOCKET(*client);
                CLOSE_SOCKET(*client);
                clientCameraIds.erase(mapped);
                client = clients.erase(client);
            }
            else
            {
                ++client;
            }
        }
        pthread_mutex_unlock(&mutex_client);

        pthread_mutex_lock(&mutex_writer);
        cameraNames.erase(cameraId);
        lastFrames.erase(cameraId);
        pthread_mutex_unlock(&mutex_writer);
    }

    void write(const std::string &cameraId, Mat frame)
    {
        pthread_mutex_lock(&mutex_writer);

        if (!frame.empty())
        {
            lastFrames[cameraId] = frame.clone();
        }

        pthread_mutex_unlock(&mutex_writer);
    }

    void setDisconnected(const std::string &cameraId, const std::string &cameraName)
    {
        pthread_mutex_lock(&mutex_writer);
        cameraNames[cameraId] = cameraName;
        lastFrames[cameraId] = createDisconnectedFrame(cameraId, cameraName);
        pthread_mutex_unlock(&mutex_writer);
    }

private:
    static Mat createDisconnectedFrame(const std::string &cameraId, const std::string &cameraName)
    {
        Mat frame(480, 640, CV_8UC3, Scalar(10, 12, 16));
        putText(frame, "CAMERA NOT CONNECTED", Point(75, 215),
                FONT_HERSHEY_SIMPLEX, 1.0, Scalar(80, 120, 245), 2, LINE_AA);
        putText(frame, cameraName, Point(75, 265),
                FONT_HERSHEY_SIMPLEX, 0.65, Scalar(220, 220, 220), 1, LINE_AA);
        putText(frame, cameraId, Point(75, 305),
                FONT_HERSHEY_SIMPLEX, 0.45, Scalar(145, 150, 160), 1, LINE_AA);
        return frame;
    }

    void Listener();
    void Writer();
    void ClientWrite(clientFrame &cf);

    std::shared_ptr<spdlog::logger> logger = Logger::get("MJPEGWriter");
};
