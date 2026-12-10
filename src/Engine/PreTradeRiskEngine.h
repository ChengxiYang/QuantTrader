#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "Common/Clock.h"
#include "Core/Config.h"
#include "Core/Instrument.h"
#include "Core/MarketData.h"
#include "Engine/OrderManager.h"
#include "Engine/PositionManager.h"

namespace qt {

// Fixed-capacity monotonic sliding-window rate limiter (zero allocations, O(1) push/prune).
class RateWindow {
   public:
    static constexpr std::size_t kCap = 1024;
    static constexpr std::size_t kMask = kCap - 1;

    inline void reset() noexcept { head_ = tail_ = 0; }

    inline std::size_t count_in_window(TimestampNs now_ns, TimestampNs window_ns) noexcept {
        while (head_ != tail_ && (now_ns - ring_[head_ & kMask]) >= window_ns) {
            ++head_;
        }
        return tail_ - head_;
    }

    inline void record(TimestampNs now_ns) noexcept {
        if (tail_ - head_ >= kCap) {
            ++head_;
        }
        ring_[tail_ & kMask] = now_ns;
        ++tail_;
    }

   private:
    std::array<TimestampNs, kCap> ring_{};
    std::size_t head_{0};
    std::size_t tail_{0};
};

// China A-Share / ETF / Futures Pre-Trade Compliance & Risk Engine.
// Runs inline on the TradingEngine core thread in O(1) with zero heap allocations.
class PreTradeRiskEngine {
   public:
    void init(const RiskConfig& cfg, std::size_t num_instruments);

    RejectReason check_new_order(const OrderRequest& req,
                                 const InstrumentMeta& meta,
                                 const MarketTick* latest_tick,
                                 const OrderManager& oms,
                                 const PositionManager& pos,
                                 Money current_daily_pnl,
                                 TimestampNs now_ns,
                                 Money* out_required_cash) noexcept;

    RejectReason check_cancel(const OrderRecord& ord,
                              const MarketTick* latest_tick,
                              TimestampNs now_ns) noexcept;

    void record_order_sent(InstrumentId inst_id, TimestampNs now_ns) noexcept;
    void record_cancel_sent(InstrumentId inst_id, TimestampNs now_ns) noexcept;

    void trigger_kill_switch() noexcept { kill_switch_ = true; }
    void reset_kill_switch() noexcept { kill_switch_ = false; }
    bool is_kill_switch_active() const noexcept { return kill_switch_; }

    uint64_t total_orders_today() const noexcept { return total_orders_today_; }
    uint64_t total_cancels_today() const noexcept { return total_cancels_today_; }
    const RiskConfig& config() const noexcept { return cfg_; }

   private:
    struct InstRiskState {
        RateWindow order_window;
        RateWindow cancel_window;
        uint64_t   orders_today{0};
        uint64_t   cancels_today{0};
    };

    RiskConfig cfg_{};
    bool kill_switch_{false};
    uint64_t total_orders_today_{0};
    uint64_t total_cancels_today_{0};
    std::vector<InstRiskState> inst_states_;
};

}  // namespace qt
