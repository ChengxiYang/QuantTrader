#pragma once

#include <cstdint>

#include "Engine/IStrategy.h"

namespace qt {

// Futures Calendar Spread Arbitrage (跨期套利: Maker-Taker & Active Pair).
// - 100% int64_t fixed-point spread & EMA.
// - Cumulative partial-fill hedging: unhedged = far_filled - near_filled - near_working (zero unhedged remainder!).
// - Strict cancel-before-replace / cancel-before-active-switch (eliminates 2x far fills).
// - Immediate chase on FAK/FOK auto-cancel without waiting full timeout.
class CalendarSpreadArbi final : public IStrategy {
   public:
    const char* name() const noexcept override { return "CalendarSpreadArbi"; }

    bool on_init(IStrategyContext& ctx, const StrategyConfig& cfg) override;
    void on_tick(IStrategyContext& ctx, const MarketTick& tick) override;
    void on_order(IStrategyContext& ctx, const OrderRecord& ord) override;
    void on_trade(IStrategyContext& ctx, const TradeRecord& trd) override;
    void on_cancel_reject(IStrategyContext& ctx, OrderId local_id, RejectReason reason) override;
    void on_timer(IStrategyContext& ctx, TimestampNs now_ns) override;

   private:
    enum class State : uint8_t {
        Idle,
        QuotingLongSpread,   // Passive far buy (long spread = +far -near)
        QuotingShortSpread,  // Passive far sell (short spread = -far +near)
        HedgingLongSpread,
        HedgingShortSpread,
        HoldingLongSpread,
        HoldingShortSpread,
        ClosingLongSpread,
        ClosingShortSpread,
    };

    struct WorkingOrder {
        OrderId     local_id{kInvalidOrderId};
        Side        side{Side::Buy};
        Offset      offset{Offset::Open};
        Price       price{0};
        Qty         qty{0};
        Qty         filled{0};
        TimestampNs send_ns{0};
        int         chase_count{0};
        bool        active{false};
        bool        canceling{false};

        void reset() noexcept {
            local_id = kInvalidOrderId;
            price = 0;
            qty = 0;
            filled = 0;
            send_ns = 0;
            chase_count = 0;
            active = false;
            canceling = false;
        }
        Qty working_rem() const noexcept { return active && qty > filled ? (qty - filled) : 0; }
    };

    void    update_ema(Price spread_mid) noexcept;
    Price   anchor_spread() const noexcept;
    Offset  pick_offset(IStrategyContext& ctx, InstrumentId id, Side side, Qty qty, bool is_close) const noexcept;
    void    manage_maker_quote(IStrategyContext& ctx, bool long_spread, bool is_close, Price target_far_px, TimestampNs now_ns) noexcept;
    void    hedge_incremental(IStrategyContext& ctx, TimestampNs now_ns) noexcept;
    void    finalize_if_balanced() noexcept;

    InstrumentId near_id_{kInvalidInstrumentId};
    InstrumentId far_id_{kInvalidInstrumentId};
    Price        price_tick_{2000};
    bool         distinguish_close_today_{true};

    // Config
    bool        use_dynamic_ema_{true};
    Price       fair_spread_{price_from_double(5.0)};
    int64_t     ema_alpha_bps_{200};  // 0.02 = 200 / 10000
    int         warmup_ticks_{30};
    Price       open_spread_{price_from_double(1.6)};
    Price       close_spread_{price_from_double(0.4)};
    Qty         lots_{1};
    Qty         min_bbo_qty_{1};
    int64_t     hedge_offset_ticks_{2};
    int64_t     chase_offset_ticks_{4};
    int64_t     requote_ticks_{1};
    TimeInForce hedge_tif_{TimeInForce::FAK};
    TimestampNs min_quote_life_ns_{500'000'000LL};
    TimestampNs max_quote_lag_ns_{1'000'000'000LL};
    TimestampNs order_timeout_ns_{2'000'000'000LL};
    int         max_chase_retries_{3};
    int         max_cancels_per_day_{400};
    bool        use_lock_position_{true};

    // Runtime state
    State        state_{State::Idle};
    Price        ema_spread_{0};
    int          ema_samples_{0};
    Qty          holding_lots_{0};
    Qty          leg_far_filled_{0};
    Qty          leg_near_filled_{0};
    WorkingOrder far_ord_;
    WorkingOrder near_ord_;
    TimestampNs  near_ts_ns_{0};
    TimestampNs  far_ts_ns_{0};
    int          cancels_today_{0};
};

}  // namespace qt
