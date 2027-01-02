#pragma once

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <csignal>
#endif

namespace ShutdownSignal {
#ifdef _WIN32
    inline volatile LONG requested = 0;

    inline BOOL WINAPI handle(DWORD event) {
        if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) return FALSE;
        InterlockedExchange(&requested, 1);
        return TRUE;
    }

    inline bool install() {
        return SetConsoleCtrlHandler(handle, TRUE) != 0;
    }
    inline bool stopRequested() {
        return InterlockedCompareExchange(&requested, 0, 0) != 0;
    }
#else
    inline volatile std::sig_atomic_t requested = 0;

    inline void handle(int) {
        requested = 1;
    }

    inline bool install() {
        struct sigaction action{};
        action.sa_handler = handle;
        sigemptyset(&action.sa_mask);
        return sigaction(SIGINT, &action, nullptr) == 0 &&
               sigaction(SIGTERM, &action, nullptr) == 0;
    }
    inline bool stopRequested() {
        return requested != 0;
    }
#endif
}  // namespace ShutdownSignal
