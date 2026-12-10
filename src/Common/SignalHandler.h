#pragma once

#include <csignal>

namespace qt {

// Install strictly POSIX async-signal-safe handlers:
// - SIGINT / SIGTERM -> set stop flag (checked by main loop)
// - SIGPIPE -> SIG_IGN (prevent crash on broken sockets)
// - SIGSEGV/SIGABRT/SIGFPE/SIGILL/SIGBUS -> write backtrace_symbols_fd & re-raise default for core dump
// Leaves SIGTRAP, SIGPROF, and NPTL RT signals untouched for gdb/perf/glibc.
void install_signal_handlers() noexcept;

bool stop_requested() noexcept;
void request_stop() noexcept;
void reset_stop_flag() noexcept;

}  // namespace qt
