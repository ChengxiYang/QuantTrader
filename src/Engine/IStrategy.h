#pragma once

#include <string_view>

#include "Core/Config.h"
#include "Core/Instrument.h"
#include "Core/MarketData.h"
#include "Core/Order.h"
#include "Engine/PositionManager.h"

namespace qt {

// Zero-allocation context interface passed into every IStrategy callback.
// All calls execute on the single TradingEngine thread (zero mutexes, zero cross-thread races).
class IStrategyContext {
   public:
    virtual ~IStrategyContext() = default;

    virtual StrategyId strategy_id() const noexcept = 0;
    virtual const InstrumentMeta* instrument(InstrumentId id) const noexcept = 0;
    virtual InstrumentId lookup_instrument(std::string_view symbol) const noexcept = 0;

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

// Built-in HFT strategy interface (statically linked, zero dynamic .so overhead).
class IStrategy {
   public:
    virtual ~IStrategy() = default;

    virtual const char* name() const noexcept = 0;

    virtual bool on_init(IStrategyContext& ctx, const StrategyConfig& cfg) = 0;
    virtual void on_start(IStrategyContext& /*ctx*/) {}
    virtual void on_stop(IStrategyContext& /*ctx*/) {}

    virtual void on_tick(IStrategyContext& ctx, const MarketTick& tick) = 0;
    virtual void on_l2_order(IStrategyContext& /*ctx*/, const L2Order& /*ord*/) {}
    virtual void on_l2_trade(IStrategyContext& /*ctx*/, const L2Trade& /*trd*/) {}

    virtual void on_order(IStrategyContext& ctx, const OrderRecord& ord) = 0;
    virtual void on_trade(IStrategyContext& ctx, const TradeRecord& trd) = 0;
    virtual void on_cancel_reject(IStrategyContext& /*ctx*/, OrderId /*local_id*/, RejectReason /*reason*/) {}
    virtual void on_gateway_state(IStrategyContext& /*ctx*/, GatewayId /*gw_id*/, GatewayState /*state*/) {}
    virtual void on_timer(IStrategyContext& /*ctx*/, TimestampNs /*now_ns*/) {}
};

}  // namespace qt
