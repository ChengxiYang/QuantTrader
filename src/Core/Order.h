#pragma once

#include <cstdint>
#include <cstring>
#include <type_traits>

#include "Common/Clock.h"
#include "Common/Macros.h"
#include "Core/Types.h"

namespace qt {

// Outbound Order Request - fits in 1 cache line (64B).
struct alignas(kCacheLineSize) OrderRequest {
    OrderId      local_id{kInvalidOrderId};
    Price        price{kInvalidPrice};
    Qty          qty{0};
    uint64_t     signal_tsc{0};        // T0 from triggering tick
    uint64_t     strategy_done_tsc{0}; // T3 before submitting to OMS/Risk
    InstrumentId inst_id{kInvalidInstrumentId};
    uint32_t     user_tag{0};
    StrategyId   strategy_id{0};
    GatewayId    gateway_id{kInvalidGatewayId};
    Side         side{Side::Buy};
    Offset       offset{Offset::None};
    OrderType    order_type{OrderType::Limit};
    TimeInForce  tif{TimeInForce::GFD};
    BusinessType biz_type{BusinessType::Cash};
    uint8_t      pad_[3]{};
};
static_assert(sizeof(OrderRequest) == 64, "OrderRequest must be 64 bytes (1 cache line)");
static_assert(std::is_trivially_copyable_v<OrderRequest>, "OrderRequest must be trivially copyable");

// Outbound Cancel Request - fits in 1 cache line (64B).
struct alignas(kCacheLineSize) CancelRequest {
    OrderId      local_id{kInvalidOrderId};
    uint64_t     gateway_order_id{0};
    uint64_t     submit_tsc{0};
    InstrumentId inst_id{kInvalidInstrumentId};
    StrategyId   strategy_id{0};
    GatewayId    gateway_id{kInvalidGatewayId};
    uint8_t      pad_[32]{};
};
static_assert(sizeof(CancelRequest) == 64, "CancelRequest must be 64 bytes (1 cache line)");
static_assert(std::is_trivially_copyable_v<CancelRequest>, "CancelRequest must be trivially copyable");

// OMS Order State Record - pre-allocated in OrderManager pool (128B = 2 cache lines).
struct alignas(kCacheLineSize) OrderRecord {
    OrderId      local_id{kInvalidOrderId};
    uint64_t     gateway_order_id{0};
    Price        price{kInvalidPrice};
    Qty          qty{0};
    Qty          filled_qty{0};
    Qty          canceled_qty{0};
    Price        avg_fill_price{0};
    Money        frozen_money{0};
    TimestampNs  create_ns{0};
    TimestampNs  update_ns{0};
    InstrumentId inst_id{kInvalidInstrumentId};
    uint32_t     user_tag{0};
    StrategyId   strategy_id{0};
    GatewayId    gateway_id{kInvalidGatewayId};
    Side         side{Side::Buy};
    Offset       offset{Offset::None};
    OrderType    order_type{OrderType::Limit};
    TimeInForce  tif{TimeInForce::GFD};
    BusinessType biz_type{BusinessType::Cash};
    OrderStatus  status{OrderStatus::PendingNew};
    RejectReason reject_reason{RejectReason::None};
    bool         cancel_requested{false};
    uint8_t      pad_[28]{};

    inline Qty leaves_qty() const noexcept {
        const Qty rem = qty - filled_qty - canceled_qty;
        return rem > 0 ? rem : 0;
    }
    inline bool is_active() const noexcept { return !is_terminal_status(status); }
};
static_assert(sizeof(OrderRecord) == 128, "OrderRecord must be 128 bytes (2 cache lines)");
static_assert(std::is_trivially_copyable_v<OrderRecord>, "OrderRecord must be trivially copyable");

// Execution Fill Record - 128B (2 cache lines).
struct alignas(kCacheLineSize) TradeRecord {
    TradeId      trade_id{0};
    OrderId      local_id{kInvalidOrderId};
    uint64_t     gateway_order_id{0};
    Price        price{0};
    Qty          qty{0};
    Money        fee{0};
    Money        stamp_duty{0};
    TimestampNs  exch_time_ns{0};
    uint64_t     recv_tsc{0};
    InstrumentId inst_id{kInvalidInstrumentId};
    uint32_t     user_tag{0};
    StrategyId   strategy_id{0};
    GatewayId    gateway_id{kInvalidGatewayId};
    Side         side{Side::Buy};
    Offset       offset{Offset::None};
    uint8_t      pad_[42]{};
};
static_assert(sizeof(TradeRecord) == 128, "TradeRecord must be 128 bytes (2 cache lines)");
static_assert(std::is_trivially_copyable_v<TradeRecord>, "TradeRecord must be trivially copyable");

enum class GatewayState : uint8_t {
    Disconnected = 0,
    Connected    = 1,
    Ready        = 2,
};

enum class ExecEventType : uint8_t {
    OrderAck     = 0,
    OrderReject  = 1,
    OrderStatus  = 2,
    Trade        = 3,
    CancelReject = 4,
    PositionSync = 5,
    AccountSync  = 6,
    GatewayState = 7,
};

// Gateway -> Engine execution event pushed via per-gateway lock-free SPSCQueue.
struct alignas(kCacheLineSize) ExecEvent {
    ExecEventType type{ExecEventType::GatewayState};
    GatewayId     gateway_id{kInvalidGatewayId};
    uint8_t       pad0_[5]{};
    uint64_t      recv_tsc{0};
    union {
        struct {
            OrderId      local_id;
            uint64_t     gateway_order_id;
            InstrumentId inst_id;
            OrderStatus  status;
            RejectReason reason;
            Qty          filled_qty;
            Qty          canceled_qty;
            Price        avg_price;
            char         msg[48];
        } order;
        TradeRecord trade;
        struct {
            InstrumentId inst_id;
            Qty          long_pre;
            Qty          long_today;
            Qty          short_pre;
            Qty          short_today;
            Price        long_avg_px;
            Price        short_avg_px;
        } position;
        struct {
            Money available_cash;
            Money total_equity;
            Money margin_used;
        } account;
        struct {
            GatewayState state;
            char         msg[48];
        } gw_state;
    };

    ExecEvent() noexcept : trade{} {}
    static ExecEvent make_trade(GatewayId gw_id, const TradeRecord& trd) noexcept {
        ExecEvent ev{};
        ev.type = ExecEventType::Trade;
        ev.gateway_id = gw_id;
        ev.recv_tsc = trd.recv_tsc;
        ev.trade = trd;
        return ev;
    }
};
static_assert(std::is_trivially_copyable_v<ExecEvent>, "ExecEvent must be trivially copyable");

}  // namespace qt
