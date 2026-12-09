#pragma once

#include <cstdint>
#include <string>

#include "Includes/HftStrategyDefs.h"

USING_NS_QT;

/*
 * 盘口微观失衡驱动的库存受控做市策略（OBI / Micro-Price Skewed Market Maker）
 *
 * 设计要点：
 * 1. 基于 WtHftEngine（SPSC 无锁队列 + 线程绑核）运行，on_tick 热路径零堆内存分配；
 * 2. 结合 1~5 档加权订单簿失衡度（OBI）与 Micro-Price 构造短周期公允价格，并叠加 Avellaneda-Stoikov
 *    风格线性库存惩罚偏移（Inventory Skew），将净敞口严格限制在 [-max_inventory, +max_inventory]；
 * 3. 内置毒流（Adverse Selection）毫秒级单边撤单防护：当 |OBI| 超过 toxic_obi_threshold 时立即撤掉
 *    逆向一侧挂单，避免在单边扫盘中被动接飞刀；
 * 4. 内置交易所合规与风控护栏：自成交防范、最小挂单存活时间、日内撤单上限、日内最大亏损熔断，
 *    以及中金所股指可选锁仓模式（use_lock_position，规避平今手续费惩罚）。
 */
class QtStraObiMarketMaker : public HftStrategy {
   public:
    explicit QtStraObiMarketMaker(const char* id);
    virtual ~QtStraObiMarketMaker();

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
    struct SideQuote {
        uint32_t localid = 0;
        double price = 0.0;
        double qty = 0.0;
        double filled_qty = 0.0;
        uint64_t send_ms = 0;
        bool active = false;
        bool cancel_pending = false;
    };

   private:
    static uint64_t encodeTimeMs(uint32_t actionDate, uint32_t actionTime) noexcept;
    static double roundToTick(double price, double tick, bool roundUp) noexcept;

    double computeWeightedObi(const QTTickData* tick) const noexcept;
    double computeMicroPrice(const QTTickData* tick) const noexcept;
    double computeMarkToMarketPnL(double midPrice) const noexcept;

    void manageSideQuote(IHftStraCtx* ctx, SideQuote& side, bool isBuy, bool allowQuote, bool toxicCancel,
                         double targetPx, uint64_t nowMs);
    uint32_t submitQuoteOrder(IHftStraCtx* ctx, bool isBuy, double price, double qty);
    void cancelAllQuotes(IHftStraCtx* ctx);

   private:
    // --- 策略配置参数 ---
    std::string _code;               // 标的标准代码，如 CFFEX.IF.IF2612 / CFFEX.T.T2612
    int32_t _depth_levels;           // 计算 OBI 使用的盘口档位数（1~5，默认 5）
    double _order_lots;              // 单边挂单手数（默认 1）
    double _max_inventory;           // 最大净持仓绝对值（手，默认 3）
    double _base_half_spread_ticks;  // 基础半价差（tick，默认 1.0）
    double _obi_alpha_ticks;         // OBI 信号对公允价的最大偏移（tick，默认 0.8）
    double _inv_skew_ticks;          // 每单位净库存的报价偏移惩罚（tick/手，默认 0.6）
    double _toxic_obi_threshold;     // 毒流撤单 OBI 阈值（[0,1]，默认 0.70）
    double _min_bbo_qty;             // 盘口一档最小挂单量门槛
    int32_t _requote_ticks;          // 改价重报最小偏移（tick，默认 1）
    uint32_t _min_quote_life_ms;     // 正常改价前最小挂单存活时间（ms，默认 300）
    uint32_t _max_cancels_per_day;   // 单交易日最大撤单次数（默认 450）
    double _max_daily_loss;          // 日内最大亏损熔断阈值（元，<=0 表示禁用）
    bool _use_lock_position;         // 中金所股指日内锁仓开关（true=开反向仓替代平今）

    // --- 合约属性 ---
    double _price_tick;
    double _vol_scale;

    // --- 运行态（热路径零堆分配） ---
    IHftStraCtx* _ctx;
    bool _channel_ready;
    bool _halted;
    double _net_inv;
    double _avg_entry_px;
    double _realized_pnl;
    uint32_t _cancel_count;
    uint64_t _last_tick_ms;

    SideQuote _bid_quote;
    SideQuote _ask_quote;
};
