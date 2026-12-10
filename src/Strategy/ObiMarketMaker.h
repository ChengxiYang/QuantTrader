#pragma once

#include <cstdint>

#include "Engine/IStrategy.h"

namespace qt {

// Order-Book-Imbalance (OBI) driven Inventory-Controlled Market Maker.
// - 100% int64_t fixed-point prices, quantities, and OBI alpha.
// - Prevents self-trade against active opposite quote, actively pulls quotes on thin/limit-locked BBO,
//   handles cancel rejections & timeouts, and respects A-share T+1 / ETF T+0 / Futures close-today rules.
class ObiMarketMaker final : public IStrategy {
   public:
    const char* name() const noexcept override { return "ObiMarketMaker"; }

    bool on_init(IStrategyContext& ctx, const StrategyConfig& cfg) override;
    void on_tick(IStrategyContext& ctx, const MarketTick& tick) override;
    void on_order(IStrategyContext& ctx, const OrderRecord& ord) override;
    void on_trade(IStrategyContext& ctx, const TradeRecord& trd) override;
    void on_cancel_reject(IStrategyContext& ctx, OrderId local_id, RejectReason reason) override;
    void on_gateway_state(IStrategyContext& ctx, GatewayId gw_id, GatewayState state) override;
    void on_timer(IStrategyContext& ctx, TimestampNs now_ns) override;

   private:
    struct SideQuote {
        OrderId     local_id{kInvalidOrderId};
        Price       price{0};
        Qty         qty{0};
        TimestampNs send_ns{0};
        TimestampNs cancel_ns{0};
        bool        active{false};
        bool        cancel_pending{false};

        void reset() noexcept {
            local_id = kInvalidOrderId;
            price = 0;
            qty = 0;
            send_ns = 0;
            cancel_ns = 0;
            active = false;
            cancel_pending = false;
        }
    };

    // OBI scaled by 10,000 in [-10000, +10000]
    int64_t compute_obi_bps(const MarketTick& tick) const noexcept;
    void    manage_side_quote(IStrategyContext& ctx,
                              bool is_bid,
                              Price target_px,
                              Qty target_qty,
                              bool toxic_pull,
                              TimestampNs now_ns) noexcept;
    void    cancel_side(IStrategyContext& ctx, SideQuote& sq, TimestampNs now_ns) noexcept;
    void    cancel_all_quotes(IStrategyContext& ctx, TimestampNs now_ns) noexcept;
    void    flatten_inventory(IStrategyContext& ctx, const MarketTick& tick) noexcept;
    OrderId submit_side_order(IStrategyContext& ctx, bool is_bid, Price px, Qty qty, TimeInForce tif) noexcept;

    InstrumentId inst_id_{kInvalidInstrumentId};
    Price        price_tick_{100};
    Qty          lot_size_{1};
    bool         is_future_{false};
    bool         is_t0_{false};
    bool         distinguish_close_today_{false};

    // Config parameters (all integer fixed-point)
    int         depth_levels_{5};
    Qty         order_lots_{1};
    Qty         max_inventory_{3};
    int64_t     base_half_spread_milli_ticks_{1000};  // 1.0 tick = 1000
    int64_t     obi_alpha_milli_ticks_{800};          // 0.8 tick = 800
    int64_t     inv_skew_milli_ticks_{600};           // 0.6 tick = 600
    int64_t     toxic_obi_bps_{7000};                 // 0.70 = 7000
    Qty         min_bbo_qty_{1};
    int64_t     requote_ticks_{1};
    TimestampNs min_quote_life_ns_{300'000'000LL};
    TimestampNs cancel_timeout_ns_{1'500'000'000LL};
    int         max_cancels_per_day_{450};
    Money       max_daily_loss_{money_from_double(20'000.0)};
    bool        use_lock_position_{false};

    // Runtime state (single-threaded on TradingEngine)
    SideQuote bid_quote_;
    SideQuote ask_quote_;
    int       cancels_today_{0};
    bool      halted_{false};
};

}  // namespace qt
