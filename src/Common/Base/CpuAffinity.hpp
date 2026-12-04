#pragma once

#include "Includes/WTSMarcos.h"

#include <cstring>

#if defined(__linux__)
#include <pthread.h>
#include <sched.h>
#endif

NS_WTP_BEGIN

/**
 * @brief Lightweight CPU affinity & spin-wait utilities for low-latency threads.
 */
class CpuAffinity {
   public:
    /**
     * @brief Pin the calling thread to a specific logical CPU core (0-based).
     * @return true if pinned successfully, false if coreId < 0 or unsupported/failed.
     */
    static inline bool pinCurrentThread(int coreId) noexcept {
#if defined(__linux__)
        if (coreId < 0) return false;
        cpu_set_t cpuset;
        CPU_ZERO(&cpuset);
        CPU_SET(static_cast<unsigned int>(coreId), &cpuset);
        return pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset) == 0;
#else
        (void)coreId;
        return false;
#endif
    }

    /**
     * @brief Set calling thread name for profiling (htop/perf). Max 15 chars on Linux.
     */
    static inline void setThreadName(const char* name) noexcept {
#if defined(__linux__)
        if (!name || !name[0]) return;
        char buf[16];
        std::strncpy(buf, name, 15);
        buf[15] = '\0';
        pthread_setname_np(pthread_self(), buf);
#else
        (void)name;
#endif
    }

    /**
     * @brief Architecture-specific spin-wait hint (PAUSE on x86_64, YIELD on ARM64).
     */
    static inline void cpuRelax() noexcept {
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__)
        __builtin_ia32_pause();
#elif defined(__aarch64__)
        __asm__ __volatile__("yield" ::: "memory");
#else
        __asm__ __volatile__("" ::: "memory");
#endif
    }
};

NS_WTP_END
