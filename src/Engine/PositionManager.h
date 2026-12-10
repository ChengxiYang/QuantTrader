#pragma once

#include <cstdint>
#include <vector>

#include "Common/Macros.h"
#include "Core/Instrument.h"
#include "Core/MarketData.h"
#include "Core/Order.h"

namespace qt {

// Per-instrument dual-sided position state (supports A-share T+1, ETF T+0, Futures Long/Short + Today/Yesterday).
struct alignas(kCacheLineSize) PositionState {
    Qty   long_pre_qty{0};
    Qty   long_today_qty{0};
    Qty   long_pending_close_pre{0};
    Qty   long_pending_close_today{0};
    Money long_cost_notional{0};  // Sum of (entry_price * qty * vol_scale)

    Qty   short_pre_qty{0};
    Qty   short_today_qty{0};
    Qty   short_pending_close_pre{0};
    Qty   short_pending_close_today{0};
    Money short_cost_notional{0};

    Money realized_pnl{0};
    Money total_fees{0};

    inline Qty long_total() const noexcept { return long_pre_qty + long_today_qty; }
    inline Qty short_total() const noexcept { return short_pre_qty + short_today_qty; }
    inline Qty net_qty() const noexcept { return long_total() - short_total(); }

    inline Qty long_avail_pre() const noexcept {
        const Qty v = long_pre_qty - long_pending_close_pre;
        return v > 0 ? v : 0;
    }
    inline Qty long_avail_today(bool is_t0) const noexcept {
        if (!is_t0) return 0;
        const Qty v = long_today_qty - long_pending_close_today;
        return v > 0 ? v : 0;
    }
    inline Qty long_avail_total(bool is_t0) const noexcept {
        return long_avail_pre() + long_avail_today(is_t0);
    }

    inline Qty short_avail_pre() const noexcept {
        const Qty v = short_pre_qty - short_pending_close_pre;
        return v > 0 ? v : 0;
    }
    inline Qty short_avail_today() const noexcept {
        const Qty v = short_today_qty - short_pending_close_today;
        return v > 0 ? v : 0;
    }
    inline Qty short_avail_total() const noexcept {
        return short_avail_pre() + short_avail_today();
    }

    inline Price long_avg_price(int32_t vol_scale) const noexcept {
        const Qty tot = long_total();
        if (tot <= 0 || vol_scale <= 0) return 0;
        return static_cast<Price>(long_cost_notional / (tot * vol_scale));
    }

    inline Price short_avg_price(int32_t vol_scale) const noexcept {
        const Qty tot = short_total();
        if (tot <= 0 || vol_scale <= 0) return 0;
        return static_cast<Price>(short_cost_notional / (tot * vol_scale));
    }

    inline Money unrealized_pnl(Price mark_px, int32_t vol_scale) const noexcept {
        if (mark_px <= 0 || vol_scale <= 0) return 0;
        Money u = 0;
        const Qty lt = long_total();
        if (lt > 0) {
            u += calc_notional(mark_px, lt, vol_scale) - long_cost_notional;
        }
        const Qty st = short_total();
        if (st > 0) {
            u += short_cost_notional - calc_notional(mark_px, st, vol_scale);
        }
        return u;
    }
};

class PositionManager {
   public:
    void init(std::size_t num_instruments, Money initial_cash);

    void set_initial_cash(Money cash) noexcept {
        initial_cash_ = cash;
        available_cash_ = cash;
    }

    void sync_position(InstrumentId id,
                       Qty long_pre,
                       Qty long_today,
                       Qty short_pre,
                       Qty short_today,
                       Price long_avg_px,
                       Price short_avg_px,
                       int32_t vol_scale) noexcept;

    void sync_account(Money available_cash) noexcept { available_cash_ = available_cash; }

    // Pre-trade availability & cash/margin check (returns RejectReason::None on pass).
    RejectReason check_availability(const OrderRequest& req,
                                    const InstrumentMeta& meta,
                                    Price ref_price,
                                    Money* out_required_cash) const noexcept;

    // Optimistic freeze upon order submission (before wire ack).
    void on_order_submit(const OrderRequest& req, const InstrumentMeta& meta, Money frozen_money) noexcept;

    // Release pending frozen qty & cash upon cancel or reject.
    void on_order_release(const OrderRecord& ord, Qty release_qty, const InstrumentMeta& meta) noexcept;

    // Apply execution fill: updates pre/today positions, realized PnL, fees, cash.
    void on_trade(const OrderRecord& ord, const TradeRecord& trd, const InstrumentMeta& meta) noexcept;

    inline const PositionState* get(InstrumentId id) const noexcept {
        return id < positions_.size() ? &positions_[id] : nullptr;
    }

    Money initial_cash() const noexcept { return initial_cash_; }
    Money available_cash() const noexcept { return available_cash_; }
    Money frozen_cash() const noexcept { return frozen_cash_; }

    Money total_realized_pnl() const noexcept;
    Money total_fees() const noexcept;
    Money total_unrealized_pnl(const std::vector<MarketTick>& latest_ticks,
                               const InstrumentRegistry& registry) const noexcept;
    Money total_daily_pnl(const std::vector<MarketTick>& latest_ticks,
                          const InstrumentRegistry& registry) const noexcept;

   private:
    static Money calc_required_margin(Price px, Qty qty, const InstrumentMeta& meta) noexcept;

    std::vector<PositionState> positions_;
    Money initial_cash_{0};
    Money available_cash_{0};
    Money frozen_cash_{0};
};

}  // namespace qt
