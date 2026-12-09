#pragma once

#include <cstdint>
#include <string>

#include "Includes/HftStrategyDefs.h"

USING_NS_QT;

/*
 * 中金所股指期货期现套利策略（IF / IH / IC / IM vs 对应宽基 ETF）
 *
 * 设计要点：
 * 1. 基于 HftStrategy / WtHftEngine（SPSC 无锁行情队列 + 线程绑核）运行，on_tick 热路径零堆内存分配；
 * 2. 使用盘口可成交基差（期货买一/卖一 vs ETF 卖一/买一 × spot_scale）计算开平仓信号，支持正向套利与可选反向套利；
 * 3. 内置 A 股现货 T+1 可卖昨仓校验、两腿行情异步/过期保护（max_quote_lag_ms）、盘口深度校验（min_bbo_qty）；
 * 4. 显式状态机 + 双腿委托跟踪与超时/拒单瘸腿保护（自动撤单 + 追单补齐）。
 */
class QtStraIndexArbi : public HftStrategy {
   public:
    explicit QtStraIndexArbi(const char* id);
    virtual ~QtStraIndexArbi();

   public:
    virtual const char* getName() override;
    virtual const char* getFactName() override;
    virtual bool init(const HftStrategyConfig& cfg) override;

    virtual void on_init(IHftStraCtx* ctx) override;
    virtual void on_session_begin(IHftStraCtx* ctx, uint32_t uTDate) override;
    virtual void on_session_end(IHftStraCtx* ctx, uint32_t uTDate) override;
    virtual void on_tick(IHftStraCtx* ctx, const char* code, QTTickData* newTick) override;
    virtual void on_trade(IHftStraCtx* ctx, uint32_t localid, const char* stdCode, bool isBuy, double vol, double price,
                          const char* userTag) override;
    virtual void on_order(IHftStraCtx* ctx, uint32_t localid, const char* stdCode, bool isBuy, double totalQty,
                          double leftQty, double price, bool isCanceled, const char* userTag) override;
    virtual void on_channel_ready(IHftStraCtx* ctx) override;
    virtual void on_channel_lost(IHftStraCtx* ctx) override;
    virtual void on_entrust(uint32_t localid, bool bSuccess, const char* message, const char* userTag) override;

   private:
    enum class ArbiState : uint8_t {
        IDLE = 0,
        OPENING_POS,  // 正向开仓中（卖期货 + 买ETF）
        HOLDING_POS,  // 持有正向套利组合
        CLOSING_POS,  // 正向平仓中（买平期货 + 卖ETF）
        OPENING_REV,  // 反向开仓中（买期货 + 卖ETF）
        HOLDING_REV,  // 持有反向套利组合
        CLOSING_REV   // 反向平仓中（卖平期货 + 买ETF）
    };

    struct QuoteSnap {
        double last_price = 0.0;
        double bid1 = 0.0;
        double ask1 = 0.0;
        double bid1_qty = 0.0;
        double ask1_qty = 0.0;
        uint32_t action_date = 0;
        uint32_t action_time = 0;  // HHMMSSmmm
        uint64_t time_ms = 0;
        bool valid = false;
    };

    struct LegOrder {
        uint32_t localid = 0;
        double target_qty = 0.0;
        double filled_qty = 0.0;
        bool is_buy = false;
        bool active = false;
        bool rejected = false;
        uint32_t chase_count = 0;
    };

   private:
    static uint64_t encodeTimeMs(uint32_t actionDate, uint32_t actionTime) noexcept;
    static double roundToTick(double price, double tick, bool roundUp) noexcept;

    double calcSpotOrderQty(double futPrice, double spotPrice) const noexcept;
    bool isQuoteFresh() const noexcept;
    bool hasSufficientSpotSellable(IHftStraCtx* ctx, double needQty) const;

    void evaluateSignals(IHftStraCtx* ctx);
    void dispatchPairOrders(IHftStraCtx* ctx, ArbiState targetState, double futLots, double spotQty);
    void checkOrderTimeout(IHftStraCtx* ctx, uint64_t nowMs);
    void handleLegCompletion(IHftStraCtx* ctx);
    void chaseUnfilledLeg(IHftStraCtx* ctx, bool isFutureLeg, uint64_t nowMs);
    void resetLegOrders() noexcept;
    void cancelWorkingOrders(IHftStraCtx* ctx);
    void logStateTransition(IHftStraCtx* ctx, ArbiState fromState, ArbiState toState, const char* reason);

   private:
    // --- 策略配置参数 ---
    std::string _fut_code;        // 期货标准合约代码，如 CFFEX.IF.IF2612
    std::string _spot_code;       // 现货 ETF 标准代码，如 SSE.ETF.510300
    double _spot_scale;           // ETF 价格映射到指数点位的缩放系数（如 510300 为 1000.0）
    double _fair_basis_pts;       // 理论基差偏移（点，贴水为负、升水为正）
    double _open_basis_pts;       // 正向套利开仓基差阈值（高于 fair_basis + open_basis 开仓）
    double _close_basis_pts;      // 正向套利平仓基差阈值（低于 fair_basis + close_basis 平仓）
    bool _allow_reverse;          // 是否允许反向套利（贴水过深时买期货 + 卖ETF底仓）
    double _rev_open_basis_pts;   // 反向套利开仓阈值（通常为负值，如 -25.0）
    double _rev_close_basis_pts;  // 反向套利平仓阈值（如 -5.0）

    double _fut_lots;         // 单组期货下单手数（默认 1）
    double _spot_qty_fixed;   // 显式指定的单组 ETF 股数（<=0 时按等市值自动计算）
    double _spot_lot_step;    // ETF 最小交易单位（A股默认 100 股）
    double _fut_vol_scale;    // 期货合约乘数（IF/IH=300, IC/IM=200，可由 WTSCommodityInfo 自动覆盖）
    double _fut_price_tick;   // 期货最小变动价位（中金所股指 0.2）
    double _spot_price_tick;  // ETF 最小变动价位（0.001）
    double _min_bbo_qty;      // 盘口一档最小挂单量门槛（期货手数）

    int32_t _price_offset_ticks;  // 首次下单激进偏移 tick 数
    int32_t _chase_offset_ticks;  // 瘸腿追单激进偏移 tick 数
    int32_t _order_flag;          // 0=Normal, 1=FAK, 2=FOK
    uint32_t _max_groups;         // 最大持仓组数（默认 1）
    uint32_t _max_quote_lag_ms;   // 期现两腿最大行情时间差（毫秒）
    uint32_t _order_timeout_ms;   // 单腿委托超时阈值（毫秒）
    uint32_t _max_chase_retries;  // 瘸腿追单最大次数
    bool _t_plus_1_spot;          // 是否启用 A 股现货 T+1 可卖昨仓校验

    // --- 运行态（热路径无堆分配） ---
    IHftStraCtx* _ctx;
    ArbiState _state;
    bool _channel_ready;
    uint32_t _holding_groups;
    double _holding_fut_lots;
    double _holding_spot_qty;
    uint64_t _leg_start_ms;
    uint64_t _last_tick_ms;

    QuoteSnap _fut_quote;
    QuoteSnap _spot_quote;
    LegOrder _fut_order;
    LegOrder _spot_order;
};
