#pragma once

#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>

#include <cstring>

namespace qt {

inline void cpu_relax() noexcept {
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#elif defined(__aarch64__) || defined(__arm__)
    asm volatile("yield" ::: "memory");
#else
    asm volatile("" ::: "memory");
#endif
}

inline bool pin_current_thread(int core_id) noexcept {
    if (core_id < 0 || core_id >= CPU_SETSIZE) {
        return false;
    }
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(core_id, &cpuset);
    return ::pthread_setaffinity_np(::pthread_self(), sizeof(cpu_set_t), &cpuset) == 0;
}

inline bool set_realtime_priority(int priority = 50) noexcept {
    if (priority < 1 || priority > 99) {
        return false;
    }
    struct sched_param param {};
    param.sched_priority = priority;
    return ::pthread_setschedparam(::pthread_self(), SCHED_FIFO, &param) == 0;
}

inline bool lock_process_memory() noexcept {
    return ::mlockall(MCL_CURRENT | MCL_FUTURE) == 0;
}

inline void set_current_thread_name(const char* name) noexcept {
    if (!name) return;
    char truncated[16]{};
    std::strncpy(truncated, name, sizeof(truncated) - 1);
    ::pthread_setname_np(::pthread_self(), truncated);
}

}  // namespace qt
