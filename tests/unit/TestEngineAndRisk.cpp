#include <gtest/gtest.h>

#include <filesystem>

#include "Core/Instrument.h"
#include "Engine/OrderManager.h"
#include "Engine/PositionManager.h"
#include "Engine/PreTradeRiskEngine.h"
#include "Engine/TradingEngine.h"
#include "Gateway/PluginLoader.h"

namespace qt {
namespace {

InstrumentRegistry make_test_registry() {
    InstrumentRegistry reg;

    InstrumentMeta stk{};
    stk.exch = Exchange::SSE;
    stk.asset_class = AssetClass::Stock;
    stk.code.assign("600000");
    stk.product.assign("STK");
    stk.price_tick = price_from_double(0.01);
    stk.upper_limit = price_from_double(11.00);
    stk.lower_limit = price_from_double(9.00);
    stk.lot_size = 100;
    stk.min_order_qty = 100;
    stk.max_limit_qty = 100'000;
    stk.vol_scale = 1;
    stk.is_t0 = false;
    stk.allow_short = false;
    stk.open_fee_rate = rate_from_double(0.0001);
    stk.close_fee_rate = rate_from_double(0.0001);
    stk.stamp_duty_rate = rate_from_double(0.0005);
    stk.margin_rate = kRateScale;
    reg.register_instrument(stk);

    InstrumentMeta etf{};
    etf.exch = Exchange::SSE;
    etf.asset_class = AssetClass::ETF;
    etf.code.assign("510300");
    etf.product.assign("ETF");
    etf.price_tick = price_from_double(0.001);
    etf.lot_size = 100;
    etf.min_order_qty = 100;
    etf.max_limit_qty = 1'000'000;
    etf.vol_scale = 1;
    etf.is_t0 = true;  // T+0 ETF test
    etf.allow_short = false;
    etf.margin_rate = kRateScale;
    reg.register_instrument(etf);

    InstrumentMeta fut{};
    fut.exch = Exchange::CFFEX;
    fut.asset_class = AssetClass::Future;
    fut.code.assign("IF2612");
    fut.product.assign("IF");
    fut.price_tick = price_from_double(0.2);
    fut.lot_size = 1;
    fut.min_order_qty = 1;
    fut.max_limit_qty = 100;
    fut.vol_scale = 300;
    fut.is_t0 = true;
    fut.distinguish_close_today = true;
    fut.allow_short = true;
    fut.open_fee_rate = rate_from_double(0.000023);
    fut.close_fee_rate = rate_from_double(0.000023);
    fut.close_today_fee_rate = rate_from_double(0.00023);
    fut.margin_rate = rate_from_double(0.12);
    reg.register_instrument(fut);

    return reg;
}

TEST(PositionAndRiskTest, AShareT1AndPriceCollarAndSTP) {
    auto reg = make_test_registry();
    const InstrumentId stk_id = reg.find_by_symbol("SSE.600000");
    const InstrumentMeta* meta = reg.get(stk_id);
    ASSERT_NE(meta, nullptr);

    OrderManager oms;
    oms.init(reg.size(), 1);
    PositionManager pos;
    pos.init(reg.size(), money_from_double(1'000'000.0));
    pos.sync_position(stk_id, 500, 0, 0, 0, price_from_double(10.00), 0, 1);

    RiskConfig rcfg{};
    rcfg.enabled = true;
    rcfg.enable_stp = true;
    rcfg.enable_price_collar = true;
    rcfg.price_collar_bps = 200;  // 2%
    rcfg.price_collar_min_ticks = 10;
    rcfg.max_orders_per_sec = 5;
    PreTradeRiskEngine risk;
    risk.init(rcfg, reg.size());

    MarketTick tk{};
    tk.inst_id = stk_id;
    tk.phase = TradingPhase::Continuous;
    tk.last_price = price_from_double(10.00);
    tk.bid_price0 = price_from_double(9.99);
    tk.ask_price0 = price_from_double(10.01);
    tk.bid_qty0 = 1000;
    tk.ask_qty0 = 1000;

    // 1. Price collar breach: buy @ 10.30 (> 10.01 * 1.02 = 10.2102)
    OrderRequest req{};
    req.inst_id = stk_id;
    req.side = Side::Buy;
    req.order_type = OrderType::Limit;
    req.price = price_from_double(10.30);
    req.qty = 100;
    Money need = 0;
    EXPECT_EQ(risk.check_new_order(req, *meta, &tk, oms, pos, 0, 1'000'000LL, &need),
              RejectReason::PriceCollarBreach);

    // 2. Invalid lot size (50 shares buy)
    req.price = price_from_double(10.00);
    req.qty = 50;
    EXPECT_EQ(risk.check_new_order(req, *meta, &tk, oms, pos, 0, 1'000'000LL, &need),
              RejectReason::InvalidLotSize);

    // 3. Valid passive buy @ 9.99
    req.price = price_from_double(9.99);
    req.qty = 200;
    EXPECT_EQ(risk.check_new_order(req, *meta, &tk, oms, pos, 0, 1'000'000LL, &need),
              RejectReason::None);
    req.local_id = oms.next_order_id();
    ASSERT_NE(oms.create_order(req, need, 1'000'000LL), nullptr);
    pos.on_order_submit(req, *meta, need);

    // 4. Pre-trade Self-Trade Prevention: sell @ 9.99 crosses resting buy @ 9.99!
    OrderRequest sell_req{};
    sell_req.inst_id = stk_id;
    sell_req.side = Side::Sell;
    sell_req.order_type = OrderType::Limit;
    sell_req.price = price_from_double(9.99);
    sell_req.qty = 100;
    EXPECT_EQ(risk.check_new_order(sell_req, *meta, &tk, oms, pos, 0, 2'000'000LL, &need),
              RejectReason::SelfTradePrevented);

    // 5. Optimistic T+1 freeze prevents double-selling 500 pre shares
    sell_req.price = price_from_double(10.02);
    sell_req.qty = 400;
    EXPECT_EQ(risk.check_new_order(sell_req, *meta, &tk, oms, pos, 0, 2'000'000LL, &need),
              RejectReason::None);
    sell_req.local_id = oms.next_order_id();
    OrderRecord* ord = oms.create_order(sell_req, 0, 2'000'000LL);
    ASSERT_NE(ord, nullptr);
    pos.on_order_submit(sell_req, *meta, 0);

    // Second sell of 200 shares must be rejected (only 100 remaining un-frozen!)
    sell_req.qty = 200;
    EXPECT_EQ(risk.check_new_order(sell_req, *meta, &tk, oms, pos, 0, 3'000'000LL, &need),
              RejectReason::InsufficientPosition);

    // Cancel first sell -> restores 400 available shares
    const Qty rel = oms.apply_status(*ord, OrderStatus::Canceled, 0, 0, 400, RejectReason::None, 4'000'000LL);
    EXPECT_EQ(rel, 400);
    pos.on_order_release(*ord, rel, *meta);
    EXPECT_EQ(pos.get(stk_id)->long_avail_pre(), 500);
}

TEST(PositionAndRiskTest, FuturesCloseTodayAndCloseYesterdayAndRateLimit) {
    auto reg = make_test_registry();
    const InstrumentId fut_id = reg.find_by_symbol("CFFEX.IF2612");
    const InstrumentMeta* meta = reg.get(fut_id);
    ASSERT_NE(meta, nullptr);
    EXPECT_TRUE(meta->is_future());

    OrderManager oms;
    oms.init(reg.size(), 1);
    PositionManager pos;
    pos.init(reg.size(), money_from_double(2'000'000.0));
    pos.sync_position(fut_id, 2, 1, 0, 0, price_from_double(4000.0), 0, 300);

    RiskConfig rcfg{};
    rcfg.enabled = true;
    rcfg.max_orders_per_sec = 2;
    PreTradeRiskEngine risk;
    risk.init(rcfg, reg.size());

    OrderRequest close_td{};
    close_td.inst_id = fut_id;
    close_td.side = Side::Sell;
    close_td.offset = Offset::CloseToday;
    close_td.price = price_from_double(4010.0);
    close_td.qty = 2;  // Only 1 today long available!
    Money need = 0;
    EXPECT_EQ(risk.check_new_order(close_td, *meta, nullptr, oms, pos, 0, 1'000'000'000LL, &need),
              RejectReason::InsufficientPosition);

    close_td.qty = 1;
    EXPECT_EQ(risk.check_new_order(close_td, *meta, nullptr, oms, pos, 0, 1'000'000'000LL, &need),
              RejectReason::None);
    risk.record_order_sent(fut_id, 1'000'000'000LL);
    risk.record_order_sent(fut_id, 1'100'000'000LL);

    // 3rd order within 1 second hits sliding-window rate limit
    EXPECT_EQ(risk.check_new_order(close_td, *meta, nullptr, oms, pos, 0, 1'200'000'000LL, &need),
              RejectReason::OrderRateLimit);
    // After window slides past 2.0s, passes again
    EXPECT_EQ(risk.check_new_order(close_td, *meta, nullptr, oms, pos, 0, 2'050'000'000LL, &need),
              RejectReason::None);
}

TEST(PluginLoaderTest, LoadMockAndExtensionGatewayPlugins) {
    // Plugins live in ${QT_PLUG_DIR} next to test binary or passed via env/relative path
    std::string plug_dir = QT_TEST_PLUGIN_DIR;
    ASSERT_TRUE(std::filesystem::exists(plug_dir));

    MarketGatewayPlugin mg;
    ASSERT_TRUE(mg.load("MockMarketGateway", plug_dir));
    EXPECT_STREQ(mg.get()->name(), "MockMarketGateway");

    TradeGatewayPlugin tg;
    ASSERT_TRUE(tg.load("MockTradeGateway", plug_dir));
    EXPECT_STREQ(tg.get()->name(), "MockTradeGateway");

    TradeGatewayPlugin fut_stub;
    ASSERT_TRUE(fut_stub.load("FuturesGatewayStub", plug_dir));
    EXPECT_STREQ(fut_stub.get()->name(), "FuturesGatewayStub");
    EXPECT_TRUE(fut_stub.get()->capabilities().supports(Exchange::CFFEX));
    EXPECT_TRUE(fut_stub.get()->capabilities().supports(AssetClass::Future));
    EXPECT_FALSE(fut_stub.get()->capabilities().supports(Exchange::SSE));

#ifdef QT_TEST_HAS_XTP
    TradeGatewayPlugin xtp_plug;
    ASSERT_TRUE(xtp_plug.load("XtpTradeGateway", plug_dir));
    EXPECT_STREQ(xtp_plug.get()->name(), "XtpTradeGateway");
    EXPECT_TRUE(xtp_plug.get()->capabilities().supports(Exchange::SSE));
    EXPECT_TRUE(xtp_plug.get()->capabilities().supports(AssetClass::ETF));
#endif
}

}  // namespace
}  // namespace qt
