#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "../backtest/BacktestEngine.h"
#include "Core/Instrument.h"
#include "Strategy/CalendarSpreadArbi.h"
#include "Strategy/IndexCashCarryArbi.h"
#include "Strategy/ObiMarketMaker.h"
#include "Strategy/StrategyFactory.h"

namespace qt {
namespace {

InstrumentRegistry make_multi_asset_registry() {
    InstrumentRegistry reg;

    InstrumentMeta t_fut{};
    t_fut.exch = Exchange::CFFEX;
    t_fut.asset_class = AssetClass::Future;
    t_fut.code.assign("T2612");
    t_fut.product.assign("T");
    t_fut.price_tick = price_from_double(0.005);
    t_fut.lot_size = 1;
    t_fut.min_order_qty = 1;
    t_fut.max_limit_qty = 100;
    t_fut.vol_scale = 10000;
    t_fut.is_t0 = true;
    t_fut.distinguish_close_today = true;
    t_fut.allow_short = true;
    t_fut.margin_rate = rate_from_double(0.03);
    reg.register_instrument(t_fut);

    InstrumentMeta if1{};
    if1.exch = Exchange::CFFEX;
    if1.asset_class = AssetClass::Future;
    if1.code.assign("IF2612");
    if1.product.assign("IF");
    if1.price_tick = price_from_double(0.2);
    if1.lot_size = 1;
    if1.min_order_qty = 1;
    if1.max_limit_qty = 100;
    if1.vol_scale = 300;
    if1.is_t0 = true;
    if1.distinguish_close_today = true;
    if1.allow_short = true;
    if1.margin_rate = rate_from_double(0.12);
    reg.register_instrument(if1);

    InstrumentMeta if2 = if1;
    if2.code.assign("IF2703");
    if2.symbol.clear();
    reg.register_instrument(if2);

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
    etf.is_t0 = false;
    etf.allow_short = false;
    etf.margin_rate = kRateScale;
    reg.register_instrument(etf);

    return reg;
}

MarketTick make_tick(InstrumentId id, Exchange ex, TimestampNs ts, Price bid1, Price ask1, Qty bq, Qty aq, Price last) {
    MarketTick tk{};
    tk.inst_id = id;
    tk.exch = ex;
    tk.phase = TradingPhase::Continuous;
    tk.exch_time_ns = ts;
    tk.last_price = last;
    tk.bid_price0 = bid1;
    tk.ask_price0 = ask1;
    tk.bid_qty0 = bq;
    tk.ask_qty0 = aq;
    tk.bid_prices[0] = bid1;
    tk.ask_prices[0] = ask1;
    tk.bid_qtys[0] = bq;
    tk.ask_qtys[0] = aq;
    tk.depth = 1;
    tk.volume = 100;
    return tk;
}

TEST(StrategyBacktestTest, ObiMarketMakerQuotesAndPullsOnThinBBO) {
    auto reg = make_multi_asset_registry();
    const InstrumentId tid = reg.find_by_symbol("CFFEX.T2612");

    BacktestConfig bt_cfg{};
    bt_cfg.order_latency_ns = 1'000'000LL;  // 1ms
    bt_cfg.queue_simulation = false;
    RiskConfig rcfg{};
    rcfg.enabled = true;

    BacktestEngine bt;
    ASSERT_TRUE(bt.init(bt_cfg, rcfg, &reg));

    StrategyConfig sc;
    sc.id = "mm_test";
    sc.type = "ObiMarketMaker";
    sc.params["code"] = "CFFEX.T2612";
    sc.params["order_lots"] = "1";
    sc.params["max_inventory"] = "3";
    sc.params["min_bbo_qty"] = "5";
    bt.add_strategy(create_builtin_strategy(sc.type), sc);

    std::vector<MarketTick> ticks;
    TimestampNs t = 1'000'000'000LL;
    // Healthy market -> MM quotes both sides
    ticks.push_back(make_tick(tid, Exchange::CFFEX, t, price_from_double(106.500), price_from_double(106.510), 20, 20, price_from_double(106.505)));
    t += 50'000'000LL;
    // Price dips through bid -> fills passive bid
    ticks.push_back(make_tick(tid, Exchange::CFFEX, t, price_from_double(106.490), price_from_double(106.500), 20, 20, price_from_double(106.495)));
    t += 50'000'000LL;
    // Thin BBO -> MM must pull resting quotes
    ticks.push_back(make_tick(tid, Exchange::CFFEX, t, price_from_double(106.490), price_from_double(106.500), 1, 1, price_from_double(106.495)));
    t += 50'000'000LL;
    ticks.push_back(make_tick(tid, Exchange::CFFEX, t, price_from_double(106.490), price_from_double(106.500), 1, 1, price_from_double(106.495)));

    const auto rep = bt.run(ticks);
    EXPECT_GE(rep.orders_sent, 2U);
    EXPECT_GE(rep.trades_executed, 1U);
    // After thin BBO pull & cancel latency elapsed, zero active resting orders remain!
    const auto* active = bt.engine().oms().active_orders(tid);
    ASSERT_NE(active, nullptr);
    EXPECT_EQ(active->count, 0U);
}

TEST(StrategyBacktestTest, IndexCashCarryArbiOpensAndClosesWithFuturesAndETF) {
    auto reg = make_multi_asset_registry();
    const InstrumentId fid = reg.find_by_symbol("CFFEX.IF2612");
    const InstrumentId sid = reg.find_by_symbol("SSE.510300");

    BacktestConfig bt_cfg{};
    bt_cfg.order_latency_ns = 1'000'000LL;
    bt_cfg.queue_simulation = false;
    RiskConfig rcfg{};
    rcfg.enabled = true;

    BacktestEngine bt;
    ASSERT_TRUE(bt.init(bt_cfg, rcfg, &reg));
    // Pre-seed 400,000 ETF shares (T+1 sellable)
    bt.set_initial_position(sid, 400'000, 0, price_from_double(4.000), 0);

    StrategyConfig sc;
    sc.id = "iarbi_test";
    sc.type = "IndexCashCarryArbi";
    sc.params["fut_code"] = "CFFEX.IF2612";
    sc.params["spot_code"] = "SSE.510300";
    sc.params["spot_scale"] = "1000";
    sc.params["open_basis_pts"] = "15.0";
    sc.params["close_basis_pts"] = "3.0";
    sc.params["fut_lots"] = "1";
    sc.params["spot_qty"] = "300000";
    bt.add_strategy(create_builtin_strategy(sc.type), sc);

    std::vector<MarketTick> ticks;
    TimestampNs t = 1'000'000'000LL;
    // Wide positive basis: fut=4020.0, spot=4.000 => basis = +20.0 >= 15.0 -> OpenPos (Short 1 IF + Buy 300k ETF)
    ticks.push_back(make_tick(sid, Exchange::SSE,   t, price_from_double(3.999), price_from_double(4.000), 500'000, 500'000, price_from_double(4.000)));
    ticks.push_back(make_tick(fid, Exchange::CFFEX, t + 100'000LL, price_from_double(4020.0), price_from_double(4020.4), 50, 50, price_from_double(4020.2)));
    // Latency elapses & fills both legs
    t += 50'000'000LL;
    ticks.push_back(make_tick(sid, Exchange::SSE,   t, price_from_double(3.999), price_from_double(4.000), 500'000, 500'000, price_from_double(4.000)));
    ticks.push_back(make_tick(fid, Exchange::CFFEX, t + 100'000LL, price_from_double(4020.0), price_from_double(4020.4), 50, 50, price_from_double(4020.2)));

    // Basis converges to +1.0 <= 3.0 -> ClosePos (Buy 1 IF + Sell 300k ETF from pre_pos)
    t += 50'000'000LL;
    ticks.push_back(make_tick(sid, Exchange::SSE,   t, price_from_double(4.000), price_from_double(4.001), 500'000, 500'000, price_from_double(4.000)));
    ticks.push_back(make_tick(fid, Exchange::CFFEX, t + 100'000LL, price_from_double(4000.6), price_from_double(4001.0), 50, 50, price_from_double(4000.8)));
    t += 50'000'000LL;
    ticks.push_back(make_tick(sid, Exchange::SSE,   t, price_from_double(4.000), price_from_double(4.001), 500'000, 500'000, price_from_double(4.000)));
    ticks.push_back(make_tick(fid, Exchange::CFFEX, t + 100'000LL, price_from_double(4000.6), price_from_double(4001.0), 50, 50, price_from_double(4000.8)));

    const auto rep = bt.run(ticks);
    EXPECT_EQ(rep.orders_sent, 4U);
    EXPECT_EQ(rep.trades_executed, 4U);
    // Futures flat after round-trip, positive profit from ~19 pts basis convergence!
    EXPECT_EQ(bt.engine().positions().get(fid)->net_qty(), 0);
    EXPECT_GT(rep.realized_pnl, 0);
}

TEST(StrategyBacktestTest, CalendarSpreadPartialFillHedgesExactCumulativeQty) {
    auto reg = make_multi_asset_registry();
    const InstrumentId nid = reg.find_by_symbol("CFFEX.IF2612");
    const InstrumentId fid = reg.find_by_symbol("CFFEX.IF2703");

    BacktestConfig bt_cfg{};
    bt_cfg.order_latency_ns = 1'000'000LL;
    bt_cfg.queue_simulation = false;
    RiskConfig rcfg{};
    rcfg.enabled = true;

    BacktestEngine bt;
    ASSERT_TRUE(bt.init(bt_cfg, rcfg, &reg));

    StrategyConfig sc;
    sc.id = "carbi_test";
    sc.type = "CalendarSpreadArbi";
    sc.params["near_code"] = "CFFEX.IF2612";
    sc.params["far_code"] = "CFFEX.IF2703";
    sc.params["use_dynamic_ema"] = "false";
    sc.params["fair_spread_pts"] = "5.0";
    sc.params["open_spread_pts"] = "1.6";
    sc.params["lots"] = "2";
    sc.params["hedge_order_flag"] = "1";  // FAK
    bt.add_strategy(create_builtin_strategy(sc.type), sc);

    std::vector<MarketTick> ticks;
    TimestampNs t = 1'000'000'000LL;
    // Near=4000, Far=4003 => spread=3.0 <= anchor(5.0)-1.6=3.4 -> quotes passive far buy @ 4003.4 (2 lots)
    ticks.push_back(make_tick(nid, Exchange::CFFEX, t, price_from_double(4000.0), price_from_double(4000.4), 50, 50, price_from_double(4000.2)));
    ticks.push_back(make_tick(fid, Exchange::CFFEX, t + 100'000LL, price_from_double(4003.0), price_from_double(4003.6), 50, 50, price_from_double(4003.2)));
    // Partial fill 1 lot on far, then 1 more lot -> near must hedge BOTH lots (net spread balanced!)
    t += 50'000'000LL;
    auto partial1 = make_tick(fid, Exchange::CFFEX, t, price_from_double(4002.8), price_from_double(4003.2), 1, 1, price_from_double(4003.2));
    partial1.volume = 1;
    ticks.push_back(partial1);
    t += 50'000'000LL;
    ticks.push_back(make_tick(nid, Exchange::CFFEX, t, price_from_double(4000.0), price_from_double(4000.4), 50, 50, price_from_double(4000.2)));
    t += 50'000'000LL;
    ticks.push_back(make_tick(fid, Exchange::CFFEX, t, price_from_double(4002.0), price_from_double(4002.4), 50, 50, price_from_double(4002.2)));
    t += 50'000'000LL;
    ticks.push_back(make_tick(nid, Exchange::CFFEX, t, price_from_double(4000.0), price_from_double(4000.4), 50, 50, price_from_double(4000.2)));

    const auto rep = bt.run(ticks);
    EXPECT_GE(rep.trades_executed, 2U);
    // Exact spread balance: far_net + near_net == 0 (zero unhedged legging exposure!)
    const Qty far_net = bt.engine().positions().get(fid)->net_qty();
    const Qty near_net = bt.engine().positions().get(nid)->net_qty();
    EXPECT_EQ(far_net + near_net, 0);
}

}  // namespace
}  // namespace qt
