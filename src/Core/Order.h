#pragma once

#include <cstdint>
#include <cstring>
#include <type_traits>

#include "Common/Clock.h"
#include "Common/Macros.h"
#include "Core/Types.h"

namespace qt {

/**
 * Outbound Order Request - fits in 1 cache line (64B).
 * 无锁队列（RingBuffer）在写入和读取订单时，通常直接做定长内存拷贝（memcpy），不需要逐字段调用复杂的构造函数或析构函数
 */
struct alignas(kCacheLineSize) OrderRequest {
    OrderId local_id{kInvalidOrderId};
    Price price{kInvalidPrice};
    Qty qty{0};
    uint64_t signal_tsc{0};         // T0 from triggering tick
    uint64_t strategy_done_tsc{0};  // T3 before submitting to OMS/Risk
    InstrumentId inst_id{kInvalidInstrumentId};
    uint32_t user_tag{0};
    StrategyId strategy_id{0};
    GatewayId gateway_id{kInvalidGatewayId};
    Side side{Side::Buy};
    Offset offset{Offset::None};
    OrderType order_type{OrderType::Limit};
    TimeInForce tif{TimeInForce::GFD};
    BusinessType biz_type{BusinessType::Cash};
    uint8_t pad_[3]{};
};
static_assert(sizeof(OrderRequest) == 64, "OrderRequest must be 64 bytes (1 cache line)");
static_assert(std::is_trivially_copyable_v<OrderRequest>, "OrderRequest must be trivially copyable");

// Outbound Cancel Request - fits in 1 cache line (64B).
struct alignas(kCacheLineSize) CancelRequest {
    OrderId local_id{kInvalidOrderId};
    uint64_t gateway_order_id{0};
    uint64_t submit_tsc{0};
    InstrumentId inst_id{kInvalidInstrumentId};
    StrategyId strategy_id{0};
    GatewayId gateway_id{kInvalidGatewayId};
    uint8_t pad_[32]{};
};
static_assert(sizeof(CancelRequest) == 64, "CancelRequest must be 64 bytes (1 cache line)");
static_assert(std::is_trivially_copyable_v<CancelRequest>, "CancelRequest must be trivially copyable");

// OMS Order State Record - pre-allocated in OrderManager pool (128B = 2 cache lines).
struct alignas(kCacheLineSize) OrderRecord {
    OrderId local_id{kInvalidOrderId};
    uint64_t gateway_order_id{0};
    Price price{kInvalidPrice};
    Qty qty{0};
    Qty filled_qty{0};
    Qty canceled_qty{0};
    Price avg_fill_price{0};
    Money frozen_money{0};
    TimestampNs create_ns{0};
    TimestampNs update_ns{0};
    InstrumentId inst_id{kInvalidInstrumentId};
    uint32_t user_tag{0};
    StrategyId strategy_id{0};
    GatewayId gateway_id{kInvalidGatewayId};
    Side side{Side::Buy};
    Offset offset{Offset::None};
    OrderType order_type{OrderType::Limit};
    TimeInForce tif{TimeInForce::GFD};
    BusinessType biz_type{BusinessType::Cash};
    OrderStatus status{OrderStatus::PendingNew};
    RejectReason reject_reason{RejectReason::None};
    bool cancel_requested{false};
    uint8_t pad_[28]{};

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
    TradeId trade_id{0};
    OrderId local_id{kInvalidOrderId};
    uint64_t gateway_order_id{0};
    Price price{0};
    Qty qty{0};
    Money fee{0};
    Money stamp_duty{0};
    TimestampNs exch_time_ns{0};
    uint64_t recv_tsc{0};
    InstrumentId inst_id{kInvalidInstrumentId};
    uint32_t user_tag{0};
    StrategyId strategy_id{0};
    GatewayId gateway_id{kInvalidGatewayId};
    Side side{Side::Buy};
    Offset offset{Offset::None};
    uint8_t pad_[42]{};
};
static_assert(sizeof(TradeRecord) == 128, "TradeRecord must be 128 bytes (2 cache lines)");
static_assert(std::is_trivially_copyable_v<TradeRecord>, "TradeRecord must be trivially copyable");

enum class GatewayState : uint8_t {
    Disconnected = 0,
    Connected = 1,
    Ready = 2,
};

enum class ExecEventType : uint8_t {
    // 委托确认
    OrderAck = 0,
    // 委托拒单
    OrderReject = 1,
    // 委托状态
    OrderStatus = 2,
    // 成交回报
    Trade = 3,
    // 撤单拒绝
    CancelReject = 4,
    // 启动/重连持仓同步
    PositionSync = 5,
    // 资金账户同步
    AccountSync = 6,
    // 柜台连接生命周期变化
    GatewayState = 7,
};

/**
 * 下游交易柜台（ITradeGateway）向核心引擎（TradingEngine）回传执行回报的统一消息载体
 * Gateway -> Engine execution event pushed via per-gateway lock-free SPSCQueue
 */
struct alignas(kCacheLineSize) ExecEvent {
    // 事件判别标签，决定应读取 union 的哪个分支
    ExecEventType type{ExecEventType::GatewayState};
    GatewayId gateway_id{kInvalidGatewayId};
    uint8_t pad0_[5]{};
    // 柜台收到回报时打下的硬件 rdtsc 时间戳
    uint64_t recv_tsc{0};
    union {
        // 对应 OrderAck、OrderReject、OrderStatus、CancelReject事件
        struct {
            OrderId local_id;
            uint64_t gateway_order_id;
            InstrumentId inst_id;
            OrderStatus status;
            RejectReason reason;
            Qty filled_qty;
            Qty canceled_qty;
            Price avg_price;
            char msg[48];
        } order;
        // 对应 Trade 事件
        TradeRecord trade;
        // 对应 PositionSync 事件
        struct {
            InstrumentId inst_id;
            Qty long_pre;
            Qty long_today;
            Qty short_pre;
            Qty short_today;
            Price long_avg_px;
            Price short_avg_px;
        } position;
        // 对应 AccountSync 事件
        struct {
            Money available_cash;
            Money total_equity;
            Money margin_used;
        } account;
        // 对应 GatewayState 事件
        struct {
            GatewayState state;
            char msg[48];
        } gw_state;
    };

    // 刻意初始化ExecEvent内部 union 中体积最大的成员 trade，保证构造出的内部联合体清零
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
