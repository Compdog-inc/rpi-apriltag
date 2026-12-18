#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
using Socket = SOCKET;
constexpr Socket invalidSocket = INVALID_SOCKET;
static void closeSocket(Socket socket) { closesocket(socket); }
#else
#include <arpa/inet.h>
#include <csignal>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
using Socket = int;
constexpr Socket invalidSocket = -1;
static void closeSocket(Socket socket) { close(socket); }
#endif

using namespace std::chrono_literals;

static Socket connectTo(unsigned short port)
{
    Socket socketHandle = socket(AF_INET, SOCK_STREAM, 0);
    if (socketHandle == invalidSocket)
        return invalidSocket;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(socketHandle, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0)
    {
        closeSocket(socketHandle);
        return invalidSocket;
    }
    return socketHandle;
}

static Socket reservePort(unsigned short port)
{
    Socket socketHandle = socket(AF_INET, SOCK_STREAM, 0);
    if (socketHandle == invalidSocket)
        return invalidSocket;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(socketHandle, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0 ||
        listen(socketHandle, 1) != 0)
    {
        closeSocket(socketHandle);
        return invalidSocket;
    }
    return socketHandle;
}

int main(int argc, char **argv)
{
    if (argc < 2 || argc > 3)
    {
        std::cerr << "usage: ShutdownProcessTest <goatvision executable> [--occupied-stream|--term]\n";
        return 2;
    }
    const std::string option = argc == 3 ? argv[2] : "";
    if (!option.empty() && option != "--occupied-stream" && option != "--term")
        return 2;
#ifdef _WIN32
    if (option == "--term")
        return 2;
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
        return 2;
#endif
    Socket webReservation = reservePort(5800);
    Socket streamReservation = reservePort(5801);
    if (webReservation == invalidSocket || streamReservation == invalidSocket)
    {
        std::cerr << "ports 5800 and 5801 must be available\n";
        if (webReservation != invalidSocket)
            closeSocket(webReservation);
        if (streamReservation != invalidSocket)
            closeSocket(streamReservation);
        return 2;
    }
    closeSocket(webReservation);
    if (option != "--occupied-stream")
    {
        closeSocket(streamReservation);
        streamReservation = invalidSocket;
    }
#ifdef _WIN32
    const auto id = GetCurrentProcessId();
#else
    const auto id = getpid();
#endif
    const auto config = std::filesystem::absolute(std::filesystem::path("build") /
                                                  ("shutdown-process-test-" + std::to_string(id)));
    if (!std::filesystem::create_directory(config))
    {
        std::cerr << "could not create isolated configuration directory\n";
        return 2;
    }
#ifdef _WIN32
    SetEnvironmentVariableW(L"LOCALAPPDATA", config.c_str());
    std::wstring executable = std::filesystem::absolute(argv[1]).wstring();
    std::wstring command = L"\"" + executable + L"\"";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_NEW_CONSOLE | CREATE_NEW_PROCESS_GROUP, nullptr, nullptr,
                        &startup, &process))
        return 2;
    CloseHandle(process.hThread);
#else
    pid_t pid = fork();
    if (pid < 0)
        return 2;
    if (pid == 0)
    {
        setsid();
        setenv("HOME", config.c_str(), 1);
        execl(argv[1], argv[1], static_cast<char *>(nullptr));
        _exit(127);
    }
#endif
    Socket web = invalidSocket;
    for (int i = 0; i < 200 && web == invalidSocket; ++i)
    {
        web = connectTo(5800);
        if (web == invalidSocket)
            std::this_thread::sleep_for(50ms);
    }
    bool ok = web != invalidSocket;
    if (ok)
    {
        const std::string request =
            "GET /ws HTTP/1.1\r\nHost: localhost:5800\r\nUpgrade: websocket\r\n"
            "Connection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
            "Sec-WebSocket-Version: 13\r\n\r\n";
        ok = send(web, request.data(), static_cast<int>(request.size()), 0) ==
             static_cast<int>(request.size());
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(web, &readable);
        timeval timeout{3, 0};
        if (ok && select(static_cast<int>(web + 1), &readable, nullptr, nullptr, &timeout) > 0)
        {
            char response[1024]{};
            const int count = recv(web, response, sizeof(response), 0);
            ok = count > 0 && std::string(response, count).find("101 Switching Protocols") != std::string::npos;
        }
        else
            ok = false;
    }
    Socket stalled = option == "--occupied-stream" ? invalidSocket : connectTo(5801);
    ok = ok && (option == "--occupied-stream" || stalled != invalidSocket);
    std::this_thread::sleep_for(30ms);

#ifdef _WIN32
    FreeConsole();
    const bool attached = AttachConsole(process.dwProcessId) != 0;
    SetConsoleCtrlHandler(nullptr, TRUE);
    const bool signalled = attached && GenerateConsoleCtrlEvent(CTRL_C_EVENT, 0) != 0;
    DWORD wait = WaitForSingleObject(process.hProcess, 5000);
    DWORD exitCode = 1;
    if (wait == WAIT_OBJECT_0)
        GetExitCodeProcess(process.hProcess, &exitCode);
    else
    {
        TerminateProcess(process.hProcess, 1);
        WaitForSingleObject(process.hProcess, 5000);
    }
    if (attached)
        FreeConsole();
    CloseHandle(process.hProcess);
    ok = ok && signalled && wait == WAIT_OBJECT_0 && exitCode == 0;
#else
    const bool signalled = kill(pid, option == "--term" ? SIGTERM : SIGINT) == 0;
    int status = 0;
    bool exited = false;
    for (int i = 0; i < 100; ++i)
    {
        if (waitpid(pid, &status, WNOHANG) == pid)
        {
            exited = true;
            break;
        }
        std::this_thread::sleep_for(50ms);
    }
    if (!exited)
    {
        kill(pid, SIGKILL);
        waitpid(pid, &status, 0);
    }
    ok = ok && signalled && exited && WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
    if (web != invalidSocket)
        closeSocket(web);
    if (stalled != invalidSocket)
        closeSocket(stalled);
    if (streamReservation != invalidSocket)
        closeSocket(streamReservation);
    std::filesystem::remove_all(config);
#ifdef _WIN32
    WSACleanup();
#endif
    std::cout << (ok ? "shutdown passed\n" : "shutdown failed\n");
    return ok ? 0 : 1;
}
