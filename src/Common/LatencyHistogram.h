#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>

#include <fmt/format.h>

namespace qt {

// Zero-allocation fixed-bucket nanosecond latency histogram.
// Resolution:
//   [0, 10us)       -> 100 ns buckets (100 buckets)
//   [10us, 100us)   -> 1 us buckets   (90 buckets)
//   [100us, 1ms)    -> 10 us buckets  (90 buckets)
//   [1ms, 10ms)     -> 100 us buckets (90 buckets)
//   >= 10ms         -> overflow bucket (1 bucket)
class LatencyHistogram {
   public:
    static constexpr std::size_t kTotalBuckets = 371;

    void reset() noexcept {
        buckets_.fill(0);
        count_ = 0;
        sum_ns_ = 0;
        min_ns_ = std::numeric_limits<uint64_t>::max();
        max_ns_ = 0;
    }

    inline void record_ns(uint64_t ns) noexcept {
        ++count_;
        sum_ns_ += ns;
        if (ns < min_ns_) min_ns_ = ns;
        if (ns > max_ns_) max_ns_ = ns;
        ++buckets_[bucket_index(ns)];
    }

    uint64_t count() const noexcept { return count_; }
    uint64_t min_ns() const noexcept { return count_ ? min_ns_ : 0; }
    uint64_t max_ns() const noexcept { return max_ns_; }
    double avg_ns() const noexcept { return count_ ? static_cast<double>(sum_ns_) / static_cast<double>(count_) : 0.0; }

    uint64_t percentile_ns(double pct) const noexcept {
        if (count_ == 0) return 0;
        const double clamped = std::clamp(pct, 0.0, 100.0);
        const uint64_t target = std::max<uint64_t>(
            1, static_cast<uint64_t>((clamped / 100.0) * static_cast<double>(count_) + 0.999999));
        uint64_t acc = 0;
        for (std::size_t i = 0; i < kTotalBuckets; ++i) {
            acc += buckets_[i];
            if (acc >= target) {
                return std::min(bucket_upper_ns(i), max_ns_);
            }
        }
        return max_ns_;
    }

    std::string summary(const char* name) const {
        return fmt::format("{} [n={}, min={}ns, p50={}ns, p90={}ns, p99={}ns, p99.9={}ns, max={}ns, avg={:.1f}ns]",
                           name, count_, min_ns(), percentile_ns(50.0), percentile_ns(90.0),
                           percentile_ns(99.0), percentile_ns(99.9), max_ns(), avg_ns());
    }

   private:
    static inline std::size_t bucket_index(uint64_t ns) noexcept {
        if (ns < 10'000ULL) {
            return static_cast<std::size_t>(ns / 100ULL);  // 0..99
        }
        if (ns < 100'000ULL) {
            return 100U + static_cast<std::size_t>((ns - 10'000ULL) / 1'000ULL);  // 100..189
        }
        if (ns < 1'000'000ULL) {
            return 190U + static_cast<std::size_t>((ns - 100'000ULL) / 10'000ULL);  // 190..279
        }
        if (ns < 10'000'000ULL) {
            return 280U + static_cast<std::size_t>((ns - 1'000'000ULL) / 100'000ULL);  // 280..369
        }
        return 370U;
    }

    static inline uint64_t bucket_upper_ns(std::size_t idx) noexcept {
        if (idx < 100U) return (idx + 1U) * 100ULL;
        if (idx < 190U) return 10'000ULL + (idx - 99U) * 1'000ULL;
        if (idx < 280U) return 100'000ULL + (idx - 189U) * 10'000ULL;
        if (idx < 370U) return 1'000'000ULL + (idx - 279U) * 100'000ULL;
        return 10'000'000ULL;
    }

    std::array<uint64_t, kTotalBuckets> buckets_{};
    uint64_t count_{0};
    uint64_t sum_ns_{0};
    uint64_t min_ns_{std::numeric_limits<uint64_t>::max()};
    uint64_t max_ns_{0};
};

}  // namespace qt
