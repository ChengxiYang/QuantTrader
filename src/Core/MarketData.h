#pragma once

#include <array>
#include <cstdint>
#include <type_traits>

#include "Common/Clock.h"
#include "Common/Macros.h"
#include "Core/Types.h"

namespace qt {

inline constexpr std::size_t kBookDepth = 10;

// Hot/Cold separated, naturally aligned, 64B cache-line aligned L1/L2 Market Snapshot.
// No strings, no doubles, no #pragma pack(1), zero default memset overhead.
struct alignas(kCacheLineSize) MarketTick {
    // --- Cache Line 0 (64 bytes): hottest fields for fast strategy filtering & BBO access ---
    InstrumentId inst_id;       // 4B
    uint32_t     seq;           // 4B
    uint64_t     recv_tsc;      // 8B (T0: gateway callback ingress TSC)
    TimestampNs  exch_time_ns;  // 8B (exchange timestamp in ns)
    Price        last_price;    // 8B
    Price        iopv;          // 8B (ETF IOPV, 0 if N/A)
    Price        bid_price0;    // 8B (L1 hot mirror)
    Price        ask_price0;    // 8B (L1 hot mirror)
    Exchange     exch;          // 1B
    TradingPhase phase;         // 1B
    uint8_t      depth;         // 1B (valid depth levels <= kBookDepth)
    uint8_t      pad0_[5];      // 5B

    // --- Cache Line 1..N: full depth & cumulative stats ---
    Qty          bid_qty0;
    Qty          ask_qty0;
    Qty          volume;        // Incremental volume
    Qty          total_volume;  // Cumulative daily volume
    Money        turnover;      // Cumulative turnover (scaled by kMoneyScale)
    Qty          open_interest; // Futures open interest
    Price        bid_prices[kBookDepth];
    Price        ask_prices[kBookDepth];
    Qty          bid_qtys[kBookDepth];
    Qty          ask_qtys[kBookDepth];

    inline Price bid_price(std::size_t lvl) const noexcept { return lvl < kBookDepth ? bid_prices[lvl] : 0; }
    inline Price ask_price(std::size_t lvl) const noexcept { return lvl < kBookDepth ? ask_prices[lvl] : 0; }
    inline Qty   bid_qty(std::size_t lvl) const noexcept   { return lvl < kBookDepth ? bid_qtys[lvl] : 0; }
    inline Qty   ask_qty(std::size_t lvl) const noexcept   { return lvl < kBookDepth ? ask_qtys[lvl] : 0; }
    inline Price mid_price() const noexcept {
        return (bid_price0 > 0 && ask_price0 > 0) ? ((bid_price0 + ask_price0) / 2) : last_price;
    }
};
static_assert(std::is_trivially_copyable_v<MarketTick>, "MarketTick must be trivially copyable");

// China A-Share L2 Order-by-Order event (SSE/SZSE 逐笔委托) - 1 cache line (64B).
struct alignas(kCacheLineSize) L2Order {
    InstrumentId inst_id;
    uint32_t     channel_no;
    uint64_t     appl_seq_num;
    uint64_t     recv_tsc;
    TimestampNs  exch_time_ns;
    Price        price;
    Qty          qty;
    Side         side;
    OrderType    order_type;
    Exchange     exch;
    uint8_t      action;  // 0=Add, 1=Delete/Cancel
    uint8_t      pad_[4];
};
static_assert(sizeof(L2Order) == 64, "L2Order should fit in 1 cache line");
static_assert(std::is_trivially_copyable_v<L2Order>, "L2Order must be trivially copyable");

// China A-Share L2 Tick-by-Tick Trade/Cancel event (SSE/SZSE 逐笔成交) - 1 cache line (64B).
struct alignas(kCacheLineSize) L2Trade {
    InstrumentId inst_id;
    uint32_t     channel_no;
    uint64_t     appl_seq_num;
    uint64_t     bid_seq;
    uint64_t     ask_seq;
    uint64_t     recv_tsc;
    Price        price;
    Qty          qty;
    uint8_t      exec_type;  // 0=Trade, 1=Cancel
    Side         aggressor_side;
    Exchange     exch;
    uint8_t      pad_[5];
};
static_assert(sizeof(L2Trade) == 64, "L2Trade should fit in 1 cache line");
static_assert(std::is_trivially_copyable_v<L2Trade>, "L2Trade must be trivially copyable");

enum class MarketEventType : uint8_t {
    Tick        = 0,
    L2Order     = 1,
    L2Trade     = 2,
    PhaseChange = 3,
    FeedGap     = 4,
};

struct alignas(kCacheLineSize) MarketEvent {
    MarketEventType type;
    Exchange        exch;
    TradingPhase    phase;
    uint8_t         pad_[5];
    uint64_t        enqueue_tsc;  // T1: pushed into SPSC
    union {
        MarketTick tick;
        L2Order    l2_order;
        L2Trade    l2_trade;
        struct {
            uint32_t channel_no;
            uint64_t expected_seq;
            uint64_t actual_seq;
        } gap;
    };

    // Intentionally uninitialized union for zero-cost in-place construction via SPSCQueue::try_emplace.
    MarketEvent() noexcept = default;

    static MarketEvent make_tick(const MarketTick& t, uint64_t enq_tsc) noexcept {
        MarketEvent ev;
        ev.type = MarketEventType::Tick;
        ev.exch = t.exch;
        ev.phase = t.phase;
        ev.enqueue_tsc = enq_tsc;
        ev.tick = t;
        return ev;
    }

    static MarketEvent make_l2_order(const L2Order& o, uint64_t enq_tsc) noexcept {
        MarketEvent ev;
        ev.type = MarketEventType::L2Order;
        ev.exch = o.exch;
        ev.phase = TradingPhase::Continuous;
        ev.enqueue_tsc = enq_tsc;
        ev.l2_order = o;
        return ev;
    }

    static MarketEvent make_l2_trade(const L2Trade& tr, uint64_t enq_tsc) noexcept {
        MarketEvent ev;
        ev.type = MarketEventType::L2Trade;
        ev.exch = tr.exch;
        ev.phase = TradingPhase::Continuous;
        ev.enqueue_tsc = enq_tsc;
        ev.l2_trade = tr;
        return ev;
    }

    static MarketEvent make_phase_change(Exchange e, TradingPhase p, uint64_t enq_tsc) noexcept {
        MarketEvent ev;
        ev.type = MarketEventType::PhaseChange;
        ev.exch = e;
        ev.phase = p;
        ev.enqueue_tsc = enq_tsc;
        return ev;
    }
};
static_assert(std::is_trivially_copyable_v<MarketEvent>, "MarketEvent must be trivially copyable");

}  // namespace qt
