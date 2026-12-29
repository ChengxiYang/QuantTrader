#include <dlfcn.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <map>
#include <string>

#include "Core/Instrument.h"
#include "Gateway/Adapters/RootNetProtocol.h"
#include "Gateway/PluginLoader.h"

namespace qt {
namespace {

InstrumentRegistry make_rootnet_test_registry() {
    InstrumentRegistry reg;

    InstrumentMeta sh_stk{};
    sh_stk.exch = Exchange::SSE;
    sh_stk.asset_class = AssetClass::Stock;
    sh_stk.code.assign("600519");
    sh_stk.product.assign("STK");
    sh_stk.price_tick = price_from_double(0.01);
    sh_stk.lot_size = 100;
    sh_stk.min_order_qty = 100;
    sh_stk.vol_scale = 1;
    sh_stk.is_t0 = false;
    reg.register_instrument(sh_stk);

    InstrumentMeta sh_etf{};
    sh_etf.exch = Exchange::SSE;
    sh_etf.asset_class = AssetClass::ETF;
    sh_etf.code.assign("510300");
    sh_etf.product.assign("ETF");
    sh_etf.price_tick = price_from_double(0.001);
    sh_etf.lot_size = 100;
    sh_etf.min_order_qty = 100;
    sh_etf.vol_scale = 1;
    sh_etf.is_t0 = true;
    reg.register_instrument(sh_etf);

    InstrumentMeta sz_stk{};
    sz_stk.exch = Exchange::SZSE;
    sz_stk.asset_class = AssetClass::Stock;
    sz_stk.code.assign("000001");
    sz_stk.product.assign("STK");
    sz_stk.price_tick = price_from_double(0.01);
    sz_stk.lot_size = 100;
    sz_stk.min_order_qty = 100;
    sz_stk.vol_scale = 1;
    sz_stk.is_t0 = false;
    reg.register_instrument(sz_stk);

    return reg;
}

rootnet::RootNetConfig make_sample_cfg() {
    rootnet::RootNetConfig cfg{};
    cfg.host = "127.0.0.1:9900";
    cfg.opt_id = "OPT01";
    cfg.opt_pwd = "secret1";
    cfg.opt_mode = "A0";
    cfg.branch_id = "0100";
    cfg.acct_id = "88001234";
    cfg.trade_pwd = "secret2";
    cfg.sh_reg_id = "A123456789";
    cfg.sz_reg_id = "0123456789";
    cfg.terminal_info = "PC;IIP=10.0.0.1;MAC=AA11BB22CC33";
    cfg.permit_mac = "AA11BB22CC33";
    cfg.client_id_prefix = "QT";
    cfg.sz_market_price_strategy = "ZT";
    cfg.ignore_stk_pool = true;
    cfg.async_cancel_action = true;
    return cfg;
}

TEST(RootNetProtocolTest, ExchangeStatusAndIdHelpers) {
    EXPECT_STREQ(rootnet::exchange_to_rn_exchid(Exchange::SSE), "0");
    EXPECT_STREQ(rootnet::exchange_to_rn_exchid(Exchange::SZSE), "1");
    EXPECT_STREQ(rootnet::exchange_to_rn_exchid(Exchange::CFFEX), "");

    EXPECT_EQ(rootnet::rn_exchid_to_exchange("0"), Exchange::SSE);
    EXPECT_EQ(rootnet::rn_exchid_to_exchange("1"), Exchange::SZSE);
    EXPECT_EQ(rootnet::rn_exchid_to_exchange("9"), Exchange::Unknown);

    EXPECT_EQ(rootnet::map_rn_status_id("00"), OrderStatus::PendingNew);
    EXPECT_EQ(rootnet::map_rn_status_id("01"), OrderStatus::New);
    EXPECT_EQ(rootnet::map_rn_status_id("02"), OrderStatus::Filled);
    EXPECT_EQ(rootnet::map_rn_status_id("03"), OrderStatus::Rejected);
    EXPECT_EQ(rootnet::map_rn_status_id("04"), OrderStatus::PendingCancel);
    EXPECT_EQ(rootnet::map_rn_status_id("05"), OrderStatus::Canceled);
    EXPECT_EQ(rootnet::map_rn_status_id("06"), OrderStatus::PartiallyFilled);
    EXPECT_EQ(rootnet::map_rn_status_id("07"), OrderStatus::Canceled);
    EXPECT_EQ(rootnet::map_rn_status_id("08"), OrderStatus::PendingCancel);

    // ClientId tag round-trip
    const OrderId lid = (123ULL << 40) | 4567ULL;
    const std::string tag = rootnet::make_client_order_tag("QT", lid);
    EXPECT_EQ(rootnet::parse_local_id_from_tag("QT", tag), lid);
    EXPECT_EQ(rootnet::parse_local_id_from_tag("OTHER", tag), kInvalidOrderId);
    EXPECT_EQ(rootnet::parse_local_id_from_tag("QT", "QT_abc"), kInvalidOrderId);
    EXPECT_EQ(rootnet::parse_local_id_from_tag("QT", ""), kInvalidOrderId);

    // Numeric & alphanumeric contractNum / knockCode -> uint64_t
    EXPECT_EQ(rootnet::string_id_to_u64("20261228000123"), 20261228000123ULL);
    EXPECT_EQ(rootnet::string_id_to_u64(""), 0ULL);
    const uint64_t h1 = rootnet::string_id_to_u64("SH_A0001Z");
    const uint64_t h2 = rootnet::string_id_to_u64("SH_A0001Z");
    const uint64_t h3 = rootnet::string_id_to_u64("SH_A0002Z");
    EXPECT_NE(h1, 0ULL);
    EXPECT_EQ(h1, h2);
    EXPECT_NE(h1, h3);

    // Case-insensitive field lookup
    std::map<std::string, std::string> row{{"ContractNum", "C9988"}, {"ReturnFlag", "2"}};
    EXPECT_EQ(rootnet::find_field_ci(row, "contractNum"), "C9988");
    EXPECT_EQ(rootnet::find_field_ci(row, "returnflag"), "2");
    EXPECT_EQ(rootnet::find_field_ci(row, "nonexistent"), "");
}

TEST(RootNetProtocolTest, SpotAndEtfOrderTypeMappingAndNewOrderFields) {
    auto reg = make_rootnet_test_registry();
    const auto cfg = make_sample_cfg();

    const InstrumentMeta* sh_stk = reg.get(reg.find_by_symbol("SSE.600519"));
    const InstrumentMeta* sh_etf = reg.get(reg.find_by_symbol("SSE.510300"));
    const InstrumentMeta* sz_stk = reg.get(reg.find_by_symbol("SZSE.000001"));
    ASSERT_NE(sh_stk, nullptr);
    ASSERT_NE(sh_etf, nullptr);
    ASSERT_NE(sz_stk, nullptr);

    // 1. SSE Limit Buy (Stock, 2 decimals)
    {
        OrderRequest req{};
        req.local_id = 1001;
        req.inst_id = sh_stk->id;
        req.side = Side::Buy;
        req.order_type = OrderType::Limit;
        req.tif = TimeInForce::GFD;
        req.price = price_from_double(1520.50);
        req.qty = 100;
        auto f = rootnet::build_new_order_fields(cfg, req, *sh_stk, cfg.sh_reg_id);
        EXPECT_EQ(f["exchId"], "0");
        EXPECT_EQ(f["stkId"], "600519");
        EXPECT_EQ(f["regId"], "A123456789");
        EXPECT_EQ(f["orderType"], "B");
        EXPECT_EQ(f["orderPrice"], "1520.50");
        EXPECT_EQ(f["orderQty"], "100");
        EXPECT_EQ(f["ClientId"], "QT_1001");
        EXPECT_EQ(f["ignorestkpool"], "Y");
        EXPECT_EQ(f.count("pricestrategy"), 0U);
    }

    // 2. SSE ETF Best5Limit Sell (3 decimals, protection price retained)
    {
        OrderRequest req{};
        req.local_id = 1002;
        req.inst_id = sh_etf->id;
        req.side = Side::Sell;
        req.order_type = OrderType::Best5Limit;
        req.price = price_from_double(4.153);
        req.qty = 1000;
        auto f = rootnet::build_new_order_fields(cfg, req, *sh_etf, cfg.sh_reg_id);
        EXPECT_EQ(f["orderType"], "WS");
        EXPECT_EQ(f["orderPrice"], "4.153");
        EXPECT_EQ(f.count("pricestrategy"), 0U);
    }

    // 3. SZSE Market Buy (2B + pricestrategy="ZT" + protection price)
    {
        OrderRequest req{};
        req.local_id = 1003;
        req.inst_id = sz_stk->id;
        req.side = Side::Buy;
        req.order_type = OrderType::Market;
        req.tif = TimeInForce::FAK;
        req.price = price_from_double(12.34);
        req.qty = 200;
        auto f = rootnet::build_new_order_fields(cfg, req, *sz_stk, cfg.sz_reg_id);
        EXPECT_EQ(f["exchId"], "1");
        EXPECT_EQ(f["orderType"], "2B");
        EXPECT_EQ(f["pricestrategy"], "ZT");
        EXPECT_EQ(f["orderPrice"], "12.34");
    }

    // 4. SZSE Market Sell (2S + orderPrice="0" + no pricestrategy)
    {
        OrderRequest req{};
        req.local_id = 1004;
        req.inst_id = sz_stk->id;
        req.side = Side::Sell;
        req.order_type = OrderType::Market;
        req.tif = TimeInForce::FAK;
        req.price = price_from_double(12.34);
        req.qty = 200;
        auto f = rootnet::build_new_order_fields(cfg, req, *sz_stk, cfg.sz_reg_id);
        EXPECT_EQ(f["orderType"], "2S");
        EXPECT_EQ(f["orderPrice"], "0");
        EXPECT_EQ(f.count("pricestrategy"), 0U);
    }

    // 5. SZSE FOK Buy/Sell -> WB / WS
    EXPECT_STREQ(rootnet::map_spot_order_type(Exchange::SZSE, Side::Buy, OrderType::Limit, TimeInForce::FOK,
                                              BusinessType::Cash)
                     .rn_order_type,
                 "WB");
    EXPECT_STREQ(rootnet::map_spot_order_type(Exchange::SZSE, Side::Sell, OrderType::Market, TimeInForce::FOK,
                                              BusinessType::Cash)
                     .rn_order_type,
                 "WS");

    // 6. ETF Creation & Redemption (KB / KS)
    {
        OrderRequest req{};
        req.local_id = 1005;
        req.inst_id = sh_etf->id;
        req.side = Side::Buy;
        req.biz_type = BusinessType::EtfCreateRedeem;
        req.price = 0;
        req.qty = 900000;
        auto f = rootnet::build_new_order_fields(cfg, req, *sh_etf, cfg.sh_reg_id);
        EXPECT_EQ(f["orderType"], "KB");
        EXPECT_EQ(f["orderPrice"], "0");
    }
    EXPECT_STREQ(rootnet::map_spot_order_type(Exchange::SSE, Side::Sell, OrderType::Limit, TimeInForce::GFD,
                                              BusinessType::EtfCreateRedeem)
                     .rn_order_type,
                 "KS");
}

TEST(RootNetProtocolTest, CancelAndBatchCancelFields) {
    auto reg = make_rootnet_test_registry();
    const auto cfg = make_sample_cfg();
    const InstrumentMeta* sh_etf = reg.get(reg.find_by_symbol("SSE.510300"));
    ASSERT_NE(sh_etf, nullptr);

    auto c1 = rootnet::build_cancel_order_fields(cfg, Exchange::SSE, "2026122800088");
    EXPECT_EQ(c1["exchId"], "0");
    EXPECT_EQ(c1["contractNum"], "2026122800088");
    EXPECT_EQ(c1["actionType"], "asynchronous");
    EXPECT_EQ(c1["acctId"], "88001234");

    auto ca_inst = rootnet::build_cancel_all_fields(cfg, sh_etf);
    EXPECT_EQ(ca_inst["stkWithdrawFlag"], "1");
    EXPECT_EQ(ca_inst["exchId"], "0");
    EXPECT_EQ(ca_inst["stkId"], "510300");

    auto ca_all = rootnet::build_cancel_all_fields(cfg, nullptr);
    EXPECT_EQ(ca_all["stkWithdrawFlag"], "1");
    EXPECT_EQ(ca_all.count("stkId"), 0U);
}

TEST(RootNetProtocolTest, ParseTradePushAllReturnFlags) {
    auto reg = make_rootnet_test_registry();
    const InstrumentId etf_id = reg.find_by_symbol("SSE.510300");
    ASSERT_NE(etf_id, kInvalidInstrumentId);

    // returnflag = 0 (Order Ack)
    {
        std::map<std::string, std::string> row{
            {"ContractNum", "900001"},
            {"exchId", "0"},
            {"stkId", "510300"},
            {"returnFlag", "0"},
        };
        ExecEvent ev{};
        std::string cnum;
        ASSERT_TRUE(rootnet::parse_trade_push_row(row, 1, 42, &reg, 12345, ev, &cnum));
        EXPECT_EQ(cnum, "900001");
        EXPECT_EQ(ev.type, ExecEventType::OrderAck);
        EXPECT_EQ(ev.order.local_id, 42U);
        EXPECT_EQ(ev.order.gateway_order_id, 900001U);
        EXPECT_EQ(ev.order.inst_id, etf_id);
        EXPECT_EQ(ev.order.status, OrderStatus::New);
    }

    // returnflag = 1 (Order Reject)
    {
        std::map<std::string, std::string> row{
            {"contractNum", "900002"},
            {"exchId", "0"},
            {"stkId", "510300"},
            {"returnflag", "1"},
            {"exchErrorCode", "20015"},
            {"memo", "Insufficient funds"},
        };
        ExecEvent ev{};
        ASSERT_TRUE(rootnet::parse_trade_push_row(row, 1, 43, &reg, 12345, ev));
        EXPECT_EQ(ev.type, ExecEventType::OrderReject);
        EXPECT_EQ(ev.order.status, OrderStatus::Rejected);
        EXPECT_EQ(ev.order.reason, RejectReason::ExchangeRejected);
        EXPECT_STREQ(ev.order.msg, "20015:Insufficient funds");
    }

    // returnflag = 2 (Trade Fill)
    {
        std::map<std::string, std::string> row{
            {"contractNum", "900001"},
            {"exchId", "0"},
            {"stkId", "510300"},
            {"returnflag", "2"},
            {"orderType", "VS"},
            {"knockCode", "88009911"},
            {"knockQty", "300"},
            {"knockPrice", "4.155"},
            {"commision", "1.25"},
        };
        ExecEvent ev{};
        std::string kcode;
        ASSERT_TRUE(rootnet::parse_trade_push_row(row, 1, 42, &reg, 99999, ev, nullptr, &kcode));
        EXPECT_EQ(kcode, "88009911");
        EXPECT_EQ(ev.type, ExecEventType::Trade);
        EXPECT_EQ(ev.trade.trade_id, 88009911ULL);
        EXPECT_EQ(ev.trade.side, Side::Sell);
        EXPECT_EQ(ev.trade.price, price_from_double(4.155));
        EXPECT_EQ(ev.trade.qty, 300);
        EXPECT_EQ(ev.trade.fee, money_from_double(1.25));
    }

    // returnflag = 3 & 4 (Exchange / Internal Cancel Success)
    for (const char* rf : {"3", "4"}) {
        std::map<std::string, std::string> row{
            {"contractNum", "900001"},
            {"exchId", "0"},
            {"stkId", "510300"},
            {"returnflag", rf},
            {"totalwithdrawqty", "700"},
        };
        ExecEvent ev{};
        ASSERT_TRUE(rootnet::parse_trade_push_row(row, 1, 42, &reg, 12345, ev));
        EXPECT_EQ(ev.type, ExecEventType::OrderStatus);
        EXPECT_EQ(ev.order.status, OrderStatus::Canceled);
        EXPECT_EQ(ev.order.canceled_qty, 700);
    }

    // returnflag = 5 (Cancel Reject)
    {
        std::map<std::string, std::string> row{
            {"contractNum", "900001"},
            {"exchId", "0"},
            {"stkId", "510300"},
            {"returnflag", "5"},
            {"exchErrorCode", "30001"},
            {"memo", "Already filled"},
        };
        ExecEvent ev{};
        ASSERT_TRUE(rootnet::parse_trade_push_row(row, 1, 42, &reg, 12345, ev));
        EXPECT_EQ(ev.type, ExecEventType::CancelReject);
        EXPECT_EQ(ev.order.reason, RejectReason::ExchangeRejected);
        EXPECT_STREQ(ev.order.msg, "30001:Already filled");
    }
}

TEST(RootNetProtocolTest, ParseAccountAndPositionRows) {
    auto reg = make_rootnet_test_registry();

    // Account sync (00800140)
    {
        std::map<std::string, std::string> row{
            {"usableAmt", "1250000.50"},
            {"accttotalamt", "2500000.75"},
            {"tradeFrozenAmt", "41500.00"},
        };
        ExecEvent ev{};
        ASSERT_TRUE(rootnet::parse_account_row(row, 0, 555, ev));
        EXPECT_EQ(ev.type, ExecEventType::AccountSync);
        EXPECT_EQ(ev.account.available_cash, money_from_double(1250000.50));
        EXPECT_EQ(ev.account.total_equity, money_from_double(2500000.75));
        EXPECT_EQ(ev.account.margin_used, money_from_double(41500.00));
    }

    // Position sync T+1 A-share stock (00300021)
    {
        std::map<std::string, std::string> row{
            {"exchId", "0"},
            {"stkId", "600519"},
            {"previousQty", "1000"},
            {"currentQty", "1500"},
            {"usableQty", "1000"},
            {"previousCost", "2250000.00"},
        };
        ExecEvent ev{};
        ASSERT_TRUE(rootnet::parse_position_row(row, 0, &reg, 555, ev));
        EXPECT_EQ(ev.type, ExecEventType::PositionSync);
        EXPECT_EQ(ev.position.inst_id, reg.find_by_symbol("SSE.600519"));
        EXPECT_EQ(ev.position.long_pre, 1000);
        EXPECT_EQ(ev.position.long_today, 500);
        EXPECT_EQ(ev.position.long_avg_px, price_from_double(1500.00));
    }

    // Position sync T+0 ETF (00300021)
    {
        std::map<std::string, std::string> row{
            {"exchId", "0"},
            {"stkId", "510300"},
            {"previousQty", "1000"},
            {"currentQty", "3000"},
            {"usableQty", "3000"},
            {"previousCost", "12450.00"},
        };
        ExecEvent ev{};
        ASSERT_TRUE(rootnet::parse_position_row(row, 0, &reg, 555, ev));
        EXPECT_EQ(ev.position.long_pre, 1000);
        EXPECT_EQ(ev.position.long_today, 2000);
        EXPECT_EQ(ev.position.long_avg_px, price_from_double(4.150));
    }

    // Unknown stock skipped cleanly
    {
        std::map<std::string, std::string> row{
            {"exchId", "0"},
            {"stkId", "999999"},
            {"currentQty", "100"},
        };
        ExecEvent ev{};
        EXPECT_FALSE(rootnet::parse_position_row(row, 0, &reg, 555, ev));
    }
}

#ifdef QT_TEST_HAS_ROOTNET
TEST(RootNetPluginTest, StagedPluginArtifactsAndConditionalLoad) {
    const std::filesystem::path plug_dir = QT_TEST_PLUGIN_DIR;
    ASSERT_TRUE(std::filesystem::exists(plug_dir / "libRootNetTradeGateway.so"));
    ASSERT_TRUE(std::filesystem::exists(plug_dir / "rootnet" / "libRNUAPI.so"));
    ASSERT_TRUE(std::filesystem::exists(plug_dir / "rootnet" / "libTerminalInfoAPI.so"));

    // libRNUAPI.so uses AVX-512 (EVEX vmovdqa64) in its .init_array static constructors.
#if defined(__x86_64__)
    if (!__builtin_cpu_supports("avx512f") || !__builtin_cpu_supports("avx512vl")) {
        GTEST_SKIP() << "Current CPU lacks AVX-512F/VL required by vendor libRNUAPI.so; "
                        "staged libRootNetTradeGateway.so verified on disk.";
    }
#endif

    // libRNUAPI.so requires libssl.so.1.1 at dlopen time (provided by compat-openssl11 on RHEL/AlmaLinux 9).
    void* ssl11 = dlopen("libssl.so.1.1", RTLD_LAZY);
    if (!ssl11) {
        GTEST_SKIP() << "libssl.so.1.1 not present on this build host (install compat-openssl11 on runtime server); "
                        "staged libRootNetTradeGateway.so verified on disk.";
    }
    dlclose(ssl11);

    TradeGatewayPlugin rn_plug;
    ASSERT_TRUE(rn_plug.load("RootNetTradeGateway", plug_dir.string()));
    EXPECT_STREQ(rn_plug.get()->name(), "RootNetTradeGateway");
    const auto cap = rn_plug.get()->capabilities();
    EXPECT_TRUE(cap.supports(Exchange::SSE));
    EXPECT_TRUE(cap.supports(Exchange::SZSE));
    EXPECT_FALSE(cap.supports(Exchange::CFFEX));
    EXPECT_TRUE(cap.supports(AssetClass::Stock));
    EXPECT_TRUE(cap.supports(AssetClass::ETF));
    EXPECT_TRUE(cap.supports_fak_fok);
    EXPECT_TRUE(cap.supports_cancel_all);
    EXPECT_TRUE(cap.supports_etf_create_redeem);
}
#endif

}  // namespace
}  // namespace qt
