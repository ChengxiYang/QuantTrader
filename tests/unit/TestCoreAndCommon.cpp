#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

#include "Common/AsyncLogger.h"
#include "Common/Clock.h"
#include "Common/LatencyHistogram.h"
#include "Common/SPSCQueue.h"
#include "Core/Instrument.h"
#include "Core/MarketData.h"
#include "Core/Order.h"
#include "Core/Types.h"
#include "Engine/L2OrderBook.h"

namespace qt {
namespace {

TEST(CoreTypesTest, FixedPointInt64PrecisionAndNotional) {
    EXPECT_EQ(price_from_double(10.25), 102'500);
    EXPECT_EQ(price_from_double(4.153), 41'530);
    EXPECT_EQ(price_from_double(106.505), 1'065'050);
    EXPECT_DOUBLE_EQ(price_to_double(40202000), 4020.2);

    // 100 lots of IF @ 4020.2 * 300 multiplier = 120,606,000 CNY -> zero overflow in int64_t Money!
    const Price px = price_from_double(4020.2);
    const Money notional = calc_notional(px, 100, 300);
    EXPECT_EQ(notional, money_from_double(120'606'000.0));

    // Exact fee at 0.000023 (23 / 1e6) = 2773.938 CNY
    const Money fee = calc_fee_by_rate(notional, rate_from_double(0.000023));
    EXPECT_EQ(fee, money_from_double(2773.938));

    // Tick rounding
    EXPECT_EQ(round_to_tick(price_from_double(4020.11), price_from_double(0.2)), price_from_double(4020.2));
    EXPECT_EQ(round_to_tick(price_from_double(4020.09), price_from_double(0.2)), price_from_double(4020.0));
}

TEST(ClockTest, CivilDateMonthAndLeapYearContinuity) {
    // Crossing month end: 2026-01-31 23:59:59.900 -> 2026-02-01 00:00:00.100 must be exactly 200ms!
    const TimestampNs t1 = encode_exchange_time_ns(20260131, 235959900);
    const TimestampNs t2 = encode_exchange_time_ns(20260201, 100);
    EXPECT_EQ(t2 - t1, 200'000'000LL);

    // Leap year boundary: 2024-02-28 -> 2024-02-29 -> 2024-03-01
    EXPECT_EQ(yyyymmdd_to_days(20240229) - yyyymmdd_to_days(20240228), 1);
    EXPECT_EQ(yyyymmdd_to_days(20240301) - yyyymmdd_to_days(20240229), 1);
}

TEST(SPSCQueueTest, SingleProducerSingleConsumerStress) {
    SPSCQueue<uint64_t, 1024> q;
    constexpr uint64_t kCount = 500'000;

    std::thread prod([&]() {
        for (uint64_t i = 1; i <= kCount; ++i) {
            q.emplace_spin(i);
        }
    });

    uint64_t expected = 1;
    while (expected <= kCount) {
        uint64_t* v = q.front();
        if (v) {
            ASSERT_EQ(*v, expected);
            q.pop();
            ++expected;
        } else {
            cpu_relax();
        }
    }
    prod.join();
    EXPECT_TRUE(q.empty());
}

TEST(LatencyHistogramTest, PercentilesAndBounds) {
    LatencyHistogram h;
    for (uint64_t i = 1; i <= 1000; ++i) {
        h.record_ns(i * 100);  // 100ns .. 100,000ns
    }
    EXPECT_EQ(h.count(), 1000U);
    EXPECT_EQ(h.min_ns(), 100U);
    EXPECT_EQ(h.max_ns(), 100'000U);
    EXPECT_GE(h.percentile_ns(50.0), 49'000U);
    EXPECT_LE(h.percentile_ns(50.0), 52'000U);
    EXPECT_GE(h.percentile_ns(99.0), 98'000U);
}

TEST(L2OrderBookTest, ReconstructionAndSequenceGapDetection) {
    L2OrderBook book;
    L2Order o1{};
    o1.appl_seq_num = 1;
    o1.side = Side::Buy;
    o1.price = price_from_double(10.00);
    o1.qty = 500;
    o1.action = 0;
    EXPECT_TRUE(book.on_l2_order(o1));

    L2Order o2{};
    o2.appl_seq_num = 2;
    o2.side = Side::Buy;
    o2.price = price_from_double(10.01);
    o2.qty = 300;
    o2.action = 0;
    EXPECT_TRUE(book.on_l2_order(o2));
    EXPECT_EQ(book.best_bid().price, price_from_double(10.01));
    EXPECT_EQ(book.best_bid().qty, 300);

    // Jump from seq 2 -> 5 triggers gap detection
    L2Trade tr{};
    tr.appl_seq_num = 5;
    tr.aggressor_side = Side::Sell;
    tr.price = price_from_double(10.01);
    tr.qty = 300;
    tr.exec_type = 0;
    EXPECT_FALSE(book.on_l2_trade(tr));
    EXPECT_EQ(book.seq_gaps(), 1U);
    EXPECT_EQ(book.best_bid().price, price_from_double(10.00));
}

TEST(StructLayoutTest, NaturallyAlignedTriviallyCopyable) {
    EXPECT_TRUE(std::is_trivially_copyable_v<MarketTick>);
    EXPECT_TRUE(std::is_trivially_copyable_v<L2Order>);
    EXPECT_TRUE(std::is_trivially_copyable_v<L2Trade>);
    EXPECT_TRUE(std::is_trivially_copyable_v<MarketEvent>);
    EXPECT_TRUE(std::is_trivially_copyable_v<OrderRequest>);
    EXPECT_TRUE(std::is_trivially_copyable_v<OrderRecord>);
    EXPECT_TRUE(std::is_trivially_copyable_v<TradeRecord>);
    EXPECT_TRUE(std::is_trivially_copyable_v<ExecEvent>);
    EXPECT_EQ(alignof(MarketTick), 64U);
    EXPECT_EQ(sizeof(OrderRequest), 64U);
    EXPECT_EQ(sizeof(OrderRecord), 128U);
}

}  // namespace
}  // namespace qt
