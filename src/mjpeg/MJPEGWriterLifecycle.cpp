#include "mjpeg/MJPEGWriter.h"

int MJPEGWriter::_write(SOCKET socket, const char *s, int len)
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

int MJPEGWriter::_read(SOCKET socket, char *buffer)
{
    int result = recv(socket, buffer, 4096, MSG_PEEK);

    if (result <= 0)
        return result;

    return result;
}

void *MJPEGWriter::listen_Helper(void *context)
{
    ((MJPEGWriter *)context)->Listener();
    return NULL;
}

void *MJPEGWriter::writer_Helper(void *context)
{
    ((MJPEGWriter *)context)->Writer();
    return NULL;
}

void *MJPEGWriter::clientWrite_Helper(void *payload)
{
    void *ctx = ((clientPayload *)payload)->context;
    clientFrame cf = ((clientPayload *)payload)->cf;

    ((MJPEGWriter *)ctx)->ClientWrite(cf);

    return NULL;
}

MJPEGWriter::MJPEGWriter(int port)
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

MJPEGWriter::~MJPEGWriter()
{
    stop();

#ifdef _WIN32
    if (winsock_initialized)
        SOCKET_CLEANUP();
#endif
}

bool MJPEGWriter::release()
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

bool MJPEGWriter::open()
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

bool MJPEGWriter::isOpened()
{
    return sock != INVALID_SOCKET;
}

void MJPEGWriter::start()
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

void MJPEGWriter::stop()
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
