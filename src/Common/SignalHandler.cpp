#include "Common/SignalHandler.h"

#include <execinfo.h>
#include <unistd.h>

#include <csignal>
#include <cstring>

namespace qt {

namespace {

volatile sig_atomic_t g_stop_flag = 0;

void handle_graceful_signal(int /*sig*/) noexcept {
    g_stop_flag = 1;
}

void handle_fatal_signal(int sig) noexcept {
    const char header[] = "\n[QuantTrader] Fatal signal received, backtrace:\n";
    ssize_t unused = ::write(STDERR_FILENO, header, sizeof(header) - 1);
    (void)unused;

    void* frames[64];
    int n = ::backtrace(frames, 64);
    ::backtrace_symbols_fd(frames, n, STDERR_FILENO);

    // Restore default handler and re-raise so the kernel produces a proper core dump.
    struct sigaction sa {};
    sa.sa_handler = SIG_DFL;
    sigemptyset(&sa.sa_mask);
    ::sigaction(sig, &sa, nullptr);
    ::raise(sig);
}

}  // namespace

void install_signal_handlers() noexcept {
    // Ignore SIGPIPE for all socket/IPC operations.
    struct sigaction ign {};
    ign.sa_handler = SIG_IGN;
    sigemptyset(&ign.sa_mask);
    ::sigaction(SIGPIPE, &ign, nullptr);

    // Graceful shutdown signals.
    struct sigaction stop_sa {};
    stop_sa.sa_handler = handle_graceful_signal;
    sigemptyset(&stop_sa.sa_mask);
    stop_sa.sa_flags = 0;
    ::sigaction(SIGINT, &stop_sa, nullptr);
    ::sigaction(SIGTERM, &stop_sa, nullptr);

    // Fatal crash signals (async-signal-safe backtrace only).
    struct sigaction fatal_sa {};
    fatal_sa.sa_handler = handle_fatal_signal;
    sigemptyset(&fatal_sa.sa_mask);
    fatal_sa.sa_flags = SA_RESETHAND;
    ::sigaction(SIGSEGV, &fatal_sa, nullptr);
    ::sigaction(SIGABRT, &fatal_sa, nullptr);
    ::sigaction(SIGFPE, &fatal_sa, nullptr);
    ::sigaction(SIGILL, &fatal_sa, nullptr);
    ::sigaction(SIGBUS, &fatal_sa, nullptr);
}

bool stop_requested() noexcept {
    return g_stop_flag != 0;
}

void request_stop() noexcept {
    g_stop_flag = 1;
}

void reset_stop_flag() noexcept {
    g_stop_flag = 0;
}

}  // namespace qt
