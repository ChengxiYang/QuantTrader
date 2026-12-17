#pragma once

#include <cstdint>

#include "Engine/IStrategy.h"

namespace qt {

// Index Futures vs ETF Cash-Carry Arbitrage (期现套利).
// - Supports multi-gateway routing (CFFEX futures gateway + SSE/SZSE ETF gateway seamlessly).
// - 100% int64_t basis calculation, explicit Canceling sub-state (zero cancel-before-confirm overfill),
//   spot+futures BBO depth checks, limit-lock protection, and immediate single-leg rejection unwind.
class IndexCashCarryArbi final : public IStrategy {
   public:
    const char* name() const noexcept override { return "IndexCashCarryArbi"; }

    bool on_init(IStrategyContext& ctx, const StrategyConfig& cfg) override;
    void on_tick(IStrategyContext& ctx, const MarketTick& tick) override;
    void on_order(IStrategyContext& ctx, const OrderRecord& ord) override;
    void on_trade(IStrategyContext& ctx, const TradeRecord& trd) override;
    void on_cancel_reject(IStrategyContext& ctx, OrderId local_id, RejectReason reason) override;
    void on_timer(IStrategyContext& ctx, TimestampNs now_ns) override;

   private:
    /**
     * @brief 股指期货与 ETF 期现套利策略的有限状态机（FSM）状态枚举
     *
     */
    enum class State : uint8_t {
        Idle,        // 空仓等待
        OpeningPos,  // 正向套利开仓中: Sell futures + Buy spot，过渡态
        HoldingPos,  // 正向套利持仓中: 持有 空期货 + 多现货 组合
        ClosingPos,  // 正向套利平仓中: Buy futures + Sell spot，过渡态
        OpeningRev,  // 反向套利开仓中: Buy futures + Sell spot，过渡态
        HoldingRev,  // 反向套利持仓中: 持有 多期货 + 空现货 组合
        ClosingRev,  // 反向套利平仓中: Sell futures + Buy spot，过渡态
    };

    struct LegState {
        OrderId local_id{kInvalidOrderId};
        Side side{Side::Buy};
        Offset offset{Offset::None};
        Qty target_qty{0};
        Qty filled_qty{0};
        TimestampNs send_ns{0};
        int chase_count{0};
        bool active{false};
        bool canceling{false};
        bool chase_after_cancel{false};

        void reset() noexcept {
            local_id = kInvalidOrderId;
            target_qty = 0;
            filled_qty = 0;
            send_ns = 0;
            chase_count = 0;
            active = false;
            canceling = false;
            chase_after_cancel = false;
        }
        Qty remain() const noexcept { return target_qty > filled_qty ? (target_qty - filled_qty) : 0; }
        bool done() const noexcept { return filled_qty >= target_qty && !active; }
    };

    Qty calc_spot_qty(Price fut_px, Price spot_px) const noexcept;
    void evaluate_signals(IStrategyContext& ctx, TimestampNs now_ns) noexcept;
    void dispatch_pair(IStrategyContext& ctx, State target_state, Qty spot_qty, TimestampNs now_ns) noexcept;
    void submit_leg(IStrategyContext& ctx, bool is_fut, LegState& leg, int64_t offset_ticks,
                    TimestampNs now_ns) noexcept;
    void handle_leg_terminal(IStrategyContext& ctx, bool is_fut, const OrderRecord& ord) noexcept;
    void check_completion(IStrategyContext& ctx) noexcept;

    InstrumentId fut_id_{kInvalidInstrumentId};   // 期现套利交易的期货腿
    InstrumentId spot_id_{kInvalidInstrumentId};  // 期现套利交易的现货腿
    Price fut_tick_{2000};
    Price spot_tick_{10};
    int32_t fut_vol_scale_{300};
    Qty spot_lot_step_{100};
    bool spot_is_t0_{false};
    bool fut_distinguish_close_today_{true};

    // Config (fixed-point Price units)
    int64_t spot_scale_int_{1000};
    Price fair_basis_{0};
    Price open_basis_{price_from_double(15.0)};
    Price close_basis_{price_from_double(3.0)};
    bool allow_reverse_{true};
    Price rev_open_basis_{price_from_double(-25.0)};
    Price rev_close_basis_{price_from_double(-5.0)};
    Qty fut_lots_{1};
    Qty fixed_spot_qty_{0};
    Qty min_bbo_qty_{1};
    int max_groups_{1};
    int64_t price_offset_ticks_{1};
    int64_t chase_offset_ticks_{3};
    TimeInForce order_tif_{TimeInForce::GFD};
    TimestampNs max_quote_lag_ns_{1'000'000'000LL};
    TimestampNs order_timeout_ns_{3'000'000'000LL};
    int max_chase_retries_{3};

    // Runtime state
    State state_{State::Idle};
    int holding_groups_{0};
    Qty holding_fut_lots_{0};
    Qty holding_spot_qty_{0};
    LegState fut_leg_;
    LegState spot_leg_;
    TimestampNs fut_ts_ns_{0};   // 期货行情最新到达时间
    TimestampNs spot_ts_ns_{0};  // 现货行情最新到达时间
};

}  // namespace qt
