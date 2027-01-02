
#pragma once

#include "logger.h"

#ifdef _WIN32

// Windows / MinGW-w64
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <pthread.h>
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>

#define PORT unsigned short
#define HOSTENT struct hostent
#define SOCKADDR struct sockaddr
#define SOCKADDR_IN struct sockaddr_in
#define ADDRPOINTER unsigned int*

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

#define SOCKET_INIT()                                     \
    []() -> bool {                                        \
        WSADATA wsaData;                                  \
        return WSAStartup(MAKEWORD(2, 2), &wsaData) == 0; \
    }()

#define SOCKET_CLEANUP() WSACleanup()

#else

// Linux / POSIX
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/signal.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

#define PORT unsigned short
#define SOCKET int
#define HOSTENT struct hostent
#define SOCKADDR struct sockaddr
#define SOCKADDR_IN struct sockaddr_in
#define ADDRPOINTER unsigned int*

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

#include <stdio.h>
#include <string.h>

#include <atomic>
#include <iostream>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifdef _WIN32

typedef int socket_len_t;

inline void socket_sleep_us(unsigned int us) {
    Sleep((us + 999) / 1000);
}

inline int socket_select(SOCKET s, fd_set* r, struct timeval* tv) {
    (void)s;
    return select(0, r, NULL, NULL, tv);
}

#else

typedef socklen_t socket_len_t;

inline void socket_sleep_us(unsigned int us) {
    usleep(us);
}

inline int socket_select(SOCKET s, fd_set* r, struct timeval* tv) {
    return select(s + 1, r, NULL, NULL, tv);
}

#endif

#include "opencv2/opencv.hpp"
#include "pipeline/PipelineProfiling.h"

using namespace cv;
using namespace std;

struct clientFrame {
    uchar* outbuf;
    int outlen;
    SOCKET client;
    std::string cameraId;
};

struct clientPayload {
    void* context;
    clientFrame cf;
};

class MJPEGWriter {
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
    std::unordered_map<std::string, uint64_t> frameVersions;
    std::unordered_map<std::string, bool> disconnectedFrames;
    std::unordered_map<SOCKET, uint64_t> clientFrameVersions;
    std::unordered_map<std::string, std::string> cameraNames;
    int port;

    bool winsock_initialized = false;

    int _write(SOCKET socket, const char* s, int len);

    int _read(SOCKET socket, char* buffer);

    static void* listen_Helper(void* context);

    static void* writer_Helper(void* context);

    static void* clientWrite_Helper(void* payload);

public:
    MJPEGWriter(int port = 0);

    ~MJPEGWriter();

    bool release();

    bool open();

    bool isOpened();

    void start();

    void stop();

    void registerCamera(const std::string& cameraId, const std::string& cameraName);

    void unregisterCamera(const std::string& cameraId);

    void write(const std::string& cameraId, Mat frame);

    void setDisconnected(const std::string& cameraId, const std::string& cameraName);
    void setProfiling(std::shared_ptr<pipeline_profiling::Aggregate> value);

private:
    static Mat createDisconnectedFrame(const std::string& cameraId, const std::string& cameraName);

    void Listener();
    void Writer();
    void ClientWrite(clientFrame& cf);

    std::shared_ptr<spdlog::logger> logger = Logger::get("MJPEGWriter");
    std::shared_ptr<pipeline_profiling::Aggregate> profiling;
};
