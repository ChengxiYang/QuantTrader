#pragma once

#include <cstdint>
#include <string>

#include "Includes/HftStrategyDefs.h"

USING_NS_WTP;

/*
 * 中金所股指期货跨期套利策略（如 IF/IH/IC/IM 当月 vs 季月）
 *
 * 设计要点：
 * 1. 基于 WtHftEngine（SPSC 无锁行情队列 + 线程绑核）运行，on_tick 热路径零堆内存分配；
 * 2. 支持两种执行模式：
 *    - Maker-Taker 模式（默认）：在流动性较薄的远月合约被动挂单赚取买卖价差，远月成交瞬间在主力近月秒级对冲；
 *    - Active-Active 模式：双腿可成交价差触达阈值时同步主动吃单；
 * 3. 支持固定锚点（fair_spread_pts）或滚动 EMA 价差均值回归（use_dynamic_ema）；
 * 4. 内置中金所日内锁仓选项（use_lock_position，规避 10 倍平今手续费）、撤单频率节流与瘸腿自动追单保护。
 */
class QtStraCalendarArbi : public HftStrategy {
   public:
    explicit QtStraCalendarArbi(const char* id);
    virtual ~QtStraCalendarArbi();

   public:
    virtual const char* getName() override;
    virtual const char* getFactName() override;
    virtual bool init(QTVariant* cfg) override;

    virtual void on_init(IHftStraCtx* ctx) override;
    virtual void on_session_begin(IHftStraCtx* ctx, uint32_t uTDate) override;
    virtual void on_session_end(IHftStraCtx* ctx, uint32_t uTDate) override;
    virtual void on_tick(IHftStraCtx* ctx, const char* code, QTTickData* newTick) override;
    virtual void on_trade(IHftStraCtx* ctx, uint32_t localid, const char* stdCode, bool isBuy, double vol,
                          double price, const char* userTag) override;
    virtual void on_order(IHftStraCtx* ctx, uint32_t localid, const char* stdCode, bool isBuy, double totalQty,
                          double leftQty, double price, bool isCanceled, const char* userTag) override;
    virtual void on_channel_ready(IHftStraCtx* ctx) override;
    virtual void on_channel_lost(IHftStraCtx* ctx) override;
    virtual void on_entrust(uint32_t localid, bool bSuccess, const char* message, const char* userTag) override;

   private:
    enum class SpreadState : uint8_t {
        IDLE = 0,
        QUOTING_SHORT_SPREAD,   // Maker-Taker: 远月挂卖单等待成交
        QUOTING_LONG_SPREAD,    // Maker-Taker: 远月挂买单等待成交
        HEDGING_SHORT_SPREAD,   // 卖远月+买近月对冲/成交进行中
        HEDGING_LONG_SPREAD,    // 买远月+卖近月对冲/成交进行中
        HOLDING_SHORT_SPREAD,   // 持有空价差（空远月 + 多近月）
        HOLDING_LONG_SPREAD,    // 持有多价差（多远月 + 空近月）
        CLOSING_SHORT_SPREAD,   // 平空价差中（买远月 + 卖近月）
        CLOSING_LONG_SPREAD     // 平多价差中（卖远月 + 买近月）
    };

    struct QuoteSnap {
        double last_price = 0.0;
        double bid1 = 0.0;
        double ask1 = 0.0;
        double bid1_qty = 0.0;
        double ask1_qty = 0.0;
        uint32_t action_date = 0;
        uint32_t action_time = 0;
        uint64_t time_ms = 0;
        bool valid = false;
    };

    struct LegOrder {
        uint32_t localid = 0;
        double price = 0.0;
        double target_qty = 0.0;
        double filled_qty = 0.0;
        bool is_buy = false;
        bool active = false;
        uint64_t send_ms = 0;
        uint32_t chase_count = 0;
    };

   private:
    static uint64_t encodeTimeMs(uint32_t actionDate, uint32_t actionTime) noexcept;
    static double roundToTick(double price, double tick, bool roundUp) noexcept;

    bool isQuoteFresh() const noexcept;
    double getSpreadAnchor() const noexcept;
    void updateSpreadEma() noexcept;

    uint32_t submitFutureOrder(IHftStraCtx* ctx, const std::string& code, bool isBuy, bool isOpen, double price,
                               double qty, const char* tag, int flag);

    void onTickMakerTaker(IHftStraCtx* ctx);
    void onTickActiveActive(IHftStraCtx* ctx);
    void manageMakerQuote(IHftStraCtx* ctx, SpreadState quoteState, bool farIsBuy, double targetFarPx);
    void triggerNearHedge(IHftStraCtx* ctx, bool nearIsBuy, bool isOpen, double qty);
    void dispatchActivePair(IHftStraCtx* ctx, SpreadState targetState, bool farIsBuy, bool isOpen, double qty);
    void checkHedgeTimeout(IHftStraCtx* ctx, uint64_t nowMs);
    void chaseLeg(IHftStraCtx* ctx, bool isNearLeg, uint64_t nowMs);
    void finalizeIfCompleted(IHftStraCtx* ctx);
    void cancelWorkingOrders(IHftStraCtx* ctx);
    void resetOrders() noexcept;
    void logTransition(IHftStraCtx* ctx, SpreadState from, SpreadState to, const char* reason);

   private:
    // --- 策略配置参数 ---
    std::string _near_code;        // 近月主力合约，如 CFFEX.IF.IF2612
    std::string _far_code;         // 远月合约，如 CFFEX.IF.IF2703
    bool _maker_taker_mode;        // true=远月被动挂单+近月主动对冲; false=双腿主动吃单
    bool _use_dynamic_ema;         // true=使用滚动EMA价差作为锚点; false=使用固定 fair_spread_pts
    double _fair_spread_pts;       // 固定理论跨期价差（远月 - 近月，点数）
    double _ema_alpha;             // 动态 EMA 平滑系数（默认 0.02）
    uint32_t _warmup_ticks;        // 动态 EMA 预热 tick 数（默认 30）

    double _open_spread_pts;       // 开仓偏离阈值（点数，>= 触发空价差，<= -触发多价差）
    double _close_spread_pts;      // 平仓回归阈值（点数）
    double _lots;                  // 单组套利手数（默认 1）
    double _price_tick;            // 最小变动价位（中金所股指 0.2）
    double _min_bbo_qty;           // 近月对冲盘口最小深度

    int32_t _hedge_offset_ticks;   // 近月对冲激进偏移 tick 数
    int32_t _chase_offset_ticks;   // 瘸腿追单偏移 tick 数
    int32_t _requote_ticks;        // Maker 挂单重报最小价差（tick）
    int32_t _hedge_order_flag;     // 近月对冲订单类型（0=Normal, 1=FAK, 2=FOK）
    uint32_t _min_quote_life_ms;   // Maker 挂单最短存活时间（防止高频撤单超限）
    uint32_t _max_quote_lag_ms;    // 近远月最大行情时间差（ms）
    uint32_t _order_timeout_ms;    // 对冲/在途单超时阈值（ms）
    uint32_t _max_chase_retries;   // 瘸腿追单上限
    uint32_t _max_cancels_per_day; // 单交易日撤单上限保护
    bool _use_lock_position;       // true=平仓改开反向新仓锁仓，规避中金所平今惩罚手续费

    // --- 运行态（零堆分配） ---
    IHftStraCtx* _ctx;
    SpreadState _state;
    bool _channel_ready;
    double _ema_spread;
    uint32_t _ema_samples;
    double _holding_lots;
    uint64_t _last_tick_ms;
    uint64_t _hedge_start_ms;
    uint32_t _cancel_count;

    QuoteSnap _near_quote;
    QuoteSnap _far_quote;
    LegOrder _near_order;
    LegOrder _far_order;
};
