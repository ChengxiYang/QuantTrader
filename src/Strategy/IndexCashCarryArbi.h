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

    // 期现套利交易的期货腿
    InstrumentId fut_id_{kInvalidInstrumentId};
    // 期现套利交易的现货腿
    InstrumentId spot_id_{kInvalidInstrumentId};
    // 期货最小变动价位，乘10000处理
    Price fut_tick_{2000};
    // 现货的最小变动价位，乘10000处理
    Price spot_tick_{10};
    // 期货合约乘数，IF/IH 为 300，IC/IM 为 200
    int32_t fut_vol_scale_{300};
    // 现货下单整手步长（A 股/ETF 通常为 100 股/份）
    Qty spot_lot_step_{100};
    // 现货是否支持 T+0 回转交易
    bool spot_is_t0_{false};
    // 期货交易所是否区分平今/平昨
    bool fut_distinguish_close_today_{true};

    // 现货价格换算到指数点位的倍率
    int64_t spot_scale_int_{1000};
    // 理论合理基差
    Price fair_basis_{0};
    // 正向套利开仓基差阈值
    Price open_basis_{price_from_double(15.0)};
    // 正向套利平仓基差阈值
    Price close_basis_{price_from_double(3.0)};
    // 是否允许反向期现套利（需预先持有可卖现货底仓）
    bool allow_reverse_{true};
    // 反向套利开仓基差阈值
    Price rev_open_basis_{price_from_double(-25.0)};
    // 反向套利平仓基差阈值
    Price rev_close_basis_{price_from_double(-5.0)};
    // 每组套利的期货腿下单手数
    Qty fut_lots_{1};
    // 固定现货下单股数，若 > 0 每次套利固定买卖该数量现货
    Qty fixed_spot_qty_{0};
    // 期货买一/卖一最小挂单量过滤门槛
    Qty min_bbo_qty_{1};
    // 允许同时持有的最大套利组数
    int max_groups_{1};
    // 首次发单相对对手盘一档的激进让价 tick 数（提高吃单成交率）
    int64_t price_offset_ticks_{1};
    // 发生瘸腿追单时的激进让价 tick 数（通常大于首次偏移）
    int64_t chase_offset_ticks_{3};
    // 委托有效类型
    TimeInForce order_tif_{TimeInForce::GFD};
    // 期货与现货行情允许的最大到达时间差（纳秒），超限视为不同步、放弃触发
    TimestampNs max_quote_lag_ns_{1'000'000'000LL};
    // 委托超时时间（纳秒），超时由 on_timer() 发起撤单并在撤成后按需追单
    TimestampNs order_timeout_ns_{3'000'000'000LL};
    // 单腿最大追单重试次数上限
    int max_chase_retries_{3};

    // 当前套利有限状态机状态
    State state_{State::Idle};
    // 当前已成交持有的套利组数
    int holding_groups_{0};
    // 当前套利组合实际持有的期货手数
    Qty holding_fut_lots_{0};
    // 当前套利组合实际持有的现货股数
    Qty holding_spot_qty_{0};
    // 当前在途批次中期货腿的委托跟踪上下文
    LegState fut_leg_;
    // 当前在途批次中现货腿的委托跟踪上下文
    LegState spot_leg_;
    // 期货行情最新到达时间
    TimestampNs fut_ts_ns_{0};
    // 现货行情最新到达时间
    TimestampNs spot_ts_ns_{0};
};

}  // namespace qt
