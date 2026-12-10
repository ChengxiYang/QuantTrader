#pragma once

#include <time.h>

#include <atomic>
#include <cstdint>
#include <thread>

#include "Common/Macros.h"

namespace qt {

using TimestampNs = int64_t;

// Read hardware cycle counter (x86_64 rdtsc / rdtscp).
inline uint64_t read_tsc() noexcept {
#if defined(__x86_64__)
    uint32_t lo = 0, hi = 0;
    asm volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return (static_cast<uint64_t>(hi) << 32) | lo;
#else
    struct timespec ts {};
    ::clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1'000'000'000ULL + static_cast<uint64_t>(ts.tv_nsec);
#endif
}

inline uint64_t read_tscp() noexcept {
#if defined(__x86_64__)
    uint32_t lo = 0, hi = 0, aux = 0;
    asm volatile("rdtscp" : "=a"(lo), "=d"(hi), "=c"(aux));
    return (static_cast<uint64_t>(hi) << 32) | lo;
#else
    return read_tsc();
#endif
}

inline TimestampNs monotonic_now_ns() noexcept {
    struct timespec ts {};
    ::clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return static_cast<TimestampNs>(ts.tv_sec) * 1'000'000'000LL + static_cast<TimestampNs>(ts.tv_nsec);
}

inline TimestampNs wall_now_ns() noexcept {
    struct timespec ts {};
    ::clock_gettime(CLOCK_REALTIME, &ts);
    return static_cast<TimestampNs>(ts.tv_sec) * 1'000'000'000LL + static_cast<TimestampNs>(ts.tv_nsec);
}

// Calibrated TSC -> nanoseconds converter (fixed-point shift avoids floating point on hot path).
class TscClock {
   public:
    static TscClock& instance() noexcept {
        static TscClock inst;
        return inst;
    }

    // Calibrate over a short monotonic interval (call once during startup).
    void calibrate(int sample_ms = 20) noexcept {
#if defined(__x86_64__)
        const TimestampNs t0 = monotonic_now_ns();
        const uint64_t c0 = read_tscp();
        struct timespec req {};
        req.tv_sec = sample_ms / 1000;
        req.tv_nsec = (sample_ms % 1000) * 1'000'000L;
        ::nanosleep(&req, nullptr);
        const uint64_t c1 = read_tscp();
        const TimestampNs t1 = monotonic_now_ns();
        const uint64_t dc = (c1 > c0) ? (c1 - c0) : 1;
        const uint64_t dt = (t1 > t0) ? static_cast<uint64_t>(t1 - t0) : 1;
        // ns = (cycles * mult_) >> 32
        const long double scale = (static_cast<long double>(dt) * (1ULL << 32)) / static_cast<long double>(dc);
        mult_.store(static_cast<uint64_t>(scale), std::memory_order_release);
#else
        (void)sample_ms;
        mult_.store(1ULL << 32, std::memory_order_release);
#endif
    }

    inline uint64_t tsc_delta_to_ns(uint64_t cycles) const noexcept {
#if defined(__x86_64__)
        const uint64_t m = mult_.load(std::memory_order_relaxed);
        const UInt128 prod = static_cast<UInt128>(cycles) * static_cast<UInt128>(m);
        return static_cast<uint64_t>(prod >> 32);
#else
        return cycles;
#endif
    }

   private:
    TscClock() noexcept { calibrate(10); }
    std::atomic<uint64_t> mult_{1ULL << 32};
};

// Howard Hinnant's O(1) lock-free civil-date to days-since-1970-01-01 conversion.
// Zero syscalls, zero localtime() races, exact across month/leap-year boundaries.
constexpr int64_t days_from_civil(int y, unsigned m, unsigned d) noexcept {
    y -= (m <= 2);
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(doe) - 719468;
}

constexpr int64_t yyyymmdd_to_days(uint32_t yyyymmdd) noexcept {
    const int y = static_cast<int>(yyyymmdd / 10000);
    const unsigned m = static_cast<unsigned>((yyyymmdd / 100) % 100);
    const unsigned d = static_cast<unsigned>(yyyymmdd % 100);
    return days_from_civil(y, m, d);
}

// Convert China exchange (YYYYMMDD, HHMMSSmmm) to exact continuous nanoseconds since 1970-01-01 (CST+8 wall scale).
constexpr TimestampNs encode_exchange_time_ns(uint32_t yyyymmdd, uint32_t hhmmssmmm) noexcept {
    const int64_t days = yyyymmdd_to_days(yyyymmdd);
    const int64_t hh = static_cast<int64_t>(hhmmssmmm / 10000000U);
    const int64_t mm = static_cast<int64_t>((hhmmssmmm / 100000U) % 100U);
    const int64_t ss = static_cast<int64_t>((hhmmssmmm / 1000U) % 100U);
    const int64_t ms = static_cast<int64_t>(hhmmssmmm % 1000U);
    const int64_t day_ms = ((hh * 60 + mm) * 60 + ss) * 1000 + ms;
    return (days * 86'400'000LL + day_ms) * 1'000'000LL;
}

}  // namespace qt
