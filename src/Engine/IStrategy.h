#pragma once

#include <string_view>

#include "Core/Config.h"
#include "Core/Instrument.h"
#include "Core/MarketData.h"
#include "Core/Order.h"
#include "Engine/PositionManager.h"

namespace qt {

/**
 * 交易引擎向策略提供的接口，包括只读状态查询、订阅与下单/撤单。
 * Zero-allocation context interface passed into every IStrategy callback.
 * All calls execute on the single TradingEngine thread (zero mutexes, zero cross-thread races).
 */
class IStrategyContext {
   public:
    virtual ~IStrategyContext() = default;

    // 获取本策略 ID
    virtual StrategyId strategy_id() const noexcept = 0;
    // 热路径 O(1) 获取合约静态元数据
    virtual const InstrumentMeta* instrument(InstrumentId id) const noexcept = 0;
    // 通过标的字符串代码查找对应的内部 InstrumentId
    virtual InstrumentId lookup_instrument(std::string_view symbol) const noexcept = 0;

    // 零拷贝读取引擎内维护的最新快照、多空/今昨仓、订单状态、资金盈亏与对应柜台就绪状态
    virtual const MarketTick* last_tick(InstrumentId id) const noexcept = 0;
    virtual const PositionState* position(InstrumentId id) const noexcept = 0;
    virtual const OrderRecord* order(OrderId local_id) const noexcept = 0;

    virtual Money available_cash() const noexcept = 0;
    virtual Money daily_pnl() const noexcept = 0;
    virtual TimestampNs now_ns() const noexcept = 0;
    virtual bool is_gateway_ready(InstrumentId id) const noexcept = 0;

    virtual bool subscribe(InstrumentId id) = 0;

    // Submit a single order (returns kInvalidOrderId on reject, populating out_reason).
    virtual OrderId send_order(const OrderRequest& req, RejectReason* out_reason = nullptr) noexcept = 0;

    // Cancel a specific active order by local_id.
    virtual bool cancel_order(OrderId local_id, RejectReason* out_reason = nullptr) noexcept = 0;

    // Cancel all active orders for an instrument belonging to this strategy.
    virtual int cancel_all(InstrumentId id) noexcept = 0;
};

/**
 * Built-in HFT strategy interface (statically linked, zero dynamic .so overhead)
 * 事件回调接口，负责把行情、回报、通道状态和定时器事件“推”给策略
 */
class IStrategy {
   public:
    virtual ~IStrategy() = default;

    virtual const char* name() const noexcept = 0;

    // 以下为生命周期接口，解析配置参数、映射 InstrumentId 并调用 ctx.subscribe()，以及启停钩子
    virtual bool on_init(IStrategyContext& ctx, const StrategyConfig& cfg) = 0;
    virtual void on_start(IStrategyContext& /*ctx*/) {}
    virtual void on_stop(IStrategyContext& /*ctx*/) {}

    // 以下为行情驱动接口，接收快照或 A 股 L2 逐笔委托/成交。L2 回调默认空实现，不需要的策略可忽略。
    virtual void on_tick(IStrategyContext& ctx, const MarketTick& tick) = 0;
    virtual void on_l2_order(IStrategyContext& /*ctx*/, const L2Order& /*ord*/) {}
    virtual void on_l2_trade(IStrategyContext& /*ctx*/, const L2Trade& /*trd*/) {}

    // 以下为执行回报接口，接收订单状态变化、成交、撤单拒绝与柜台断线/就绪通知。
    virtual void on_order(IStrategyContext& ctx, const OrderRecord& ord) = 0;
    virtual void on_trade(IStrategyContext& ctx, const TradeRecord& trd) = 0;
    virtual void on_cancel_reject(IStrategyContext& /*ctx*/, OrderId /*local_id*/, RejectReason /*reason*/) {}
    virtual void on_gateway_state(IStrategyContext& /*ctx*/, GatewayId /*gw_id*/, GatewayState /*state*/) {}

    // 定时驱动，用于撤单超时、瘸腿重试等周期检查，避免策略自行创建线程或 sleep
    virtual void on_timer(IStrategyContext& /*ctx*/, TimestampNs /*now_ns*/) {}
};

}  // namespace qt
