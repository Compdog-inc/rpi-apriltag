#include "control/ShutdownSignal.h"

#include <chrono>
#include <csignal>
#include <iostream>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

using namespace std::chrono_literals;

static bool testSignal(int signalNumber)
{
    int ready[2];
    if (pipe(ready) != 0)
        return false;
    const pid_t child = fork();
    if (child == 0)
    {
        close(ready[0]);
        if (!ShutdownSignal::install())
            _exit(2);
        std::jthread worker([](std::stop_token stop)
                            { while (!stop.stop_requested()) std::this_thread::sleep_for(10ms); });
        const char byte = 'R';
        if (write(ready[1], &byte, 1) != 1)
            _exit(2);
        close(ready[1]);
        while (!ShutdownSignal::stopRequested())
            std::this_thread::sleep_for(10ms);
        worker.request_stop();
        worker.join();
        _exit(0);
    }
    close(ready[1]);
    if (child < 0)
    {
        close(ready[0]);
        return false;
    }
    char byte = 0;
    const bool readyOk = read(ready[0], &byte, 1) == 1 && byte == 'R';
    close(ready[0]);
    const bool signalled = readyOk && kill(child, signalNumber) == 0;
    int status = 0;
    for (int i = 0; i < 200; ++i)
    {
        if (waitpid(child, &status, WNOHANG) == child)
            return signalled && WIFEXITED(status) && WEXITSTATUS(status) == 0;
        std::this_thread::sleep_for(10ms);
    }
    kill(child, SIGKILL);
    waitpid(child, &status, 0);
    return false;
}

int main()
{
    const bool interrupt = testSignal(SIGINT);
    const bool terminate = testSignal(SIGTERM);
    std::cout << (interrupt && terminate ? "signal shutdown passed\n" : "signal shutdown failed\n");
    return interrupt && terminate ? 0 : 1;
}
