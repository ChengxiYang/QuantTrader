// End-to-End Microsecond Tick-to-Trade Latency & Zero-Heap-Allocation Benchmark.
// Measures:
//   1. SPSC Queue transit latency (T1 -> T2)
//   2. Strategy on_tick latency (T2 -> T3)
//   3. Full Tick-to-Trade latency (T0 -> T4: ingress -> SPSC -> Engine -> ObiMarketMaker -> PreTradeRisk -> OMS -> Gateway)
//   4. Exact count of dynamic heap allocations (`operator new`) during 100,000 hot-path ticks (must be 0!)

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <new>

#include "Common/AsyncLogger.h"
#include "Common/Clock.h"
#include "Common/LatencyHistogram.h"
#include "Core/Instrument.h"
#include "Engine/TradingEngine.h"
#include "Strategy/ObiMarketMaker.h"

namespace {

std::atomic<bool> g_track_allocs{false};
std::atomic<uint64_t> g_alloc_count{0};

}  // namespace

void* operator new(std::size_t sz) {
    if (g_track_allocs.load(std::memory_order_relaxed)) {
        g_alloc_count.fetch_add(1, std::memory_order_relaxed);
    }
    void* p = std::malloc(sz == 0 ? 1 : sz);
    if (!p) throw std::bad_alloc();
    return p;
}

void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

namespace qt {

class BenchNullTradeGateway final : public ITradeGateway {
   public:
    const char* name() const noexcept override { return "BenchNullTradeGateway"; }
    GatewayCapabilities capabilities() const noexcept override { return GatewayCapabilities{}; }
    bool init(GatewayId gw_id, const char*, const InstrumentRegistry*, ITradeSink* sink) override {
        gw_id_ = gw_id;
        sink_ = sink;
        return true;
    }
    bool start() override { return true; }
    void stop() override {}
    bool is_ready() const noexcept override { return true; }

    void set_external_t2t_probe(const uint64_t* tick_start_tsc, LatencyHistogram* hist) noexcept {
        ext_tick_start_tsc_ = tick_start_tsc;
        ext_t2t_hist_ = hist;
    }

    int send_order(const OrderRequest& req, uint64_t* out_gw_order_id) noexcept override {
        if (ext_tick_start_tsc_ && ext_t2t_hist_) {
            const uint64_t now_tsc = read_tsc();
            const uint64_t t0 = *ext_tick_start_tsc_;
            if (t0 > 0 && now_tsc >= t0) {
                ext_t2t_hist_->record_ns(TscClock::instance().tsc_delta_to_ns(now_tsc - t0));
            }
        }
        const uint64_t gw_oid = ++seq_;
        if (out_gw_order_id) *out_gw_order_id = gw_oid;
        ++orders_received_;
        // Immediately fill via SPSC sink to keep active order count bounded
        ExecEvent ev{};
        ev.type = ExecEventType::Trade;
        ev.gateway_id = gw_id_;
        ev.trade.trade_id = gw_oid;
        ev.trade.local_id = req.local_id;
        ev.trade.gateway_order_id = gw_oid;
        ev.trade.inst_id = req.inst_id;
        ev.trade.side = req.side;
        ev.trade.offset = req.offset;
        ev.trade.price = req.price;
        ev.trade.qty = req.qty;
        sink_->on_exec_event(ev);
        return 0;
    }

    int cancel_order(const CancelRequest& req) noexcept override {
        ExecEvent ev{};
        ev.type = ExecEventType::OrderStatus;
        ev.gateway_id = gw_id_;
        ev.order.local_id = req.local_id;
        ev.order.status = OrderStatus::Canceled;
        sink_->on_exec_event(ev);
        return 0;
    }

    uint64_t orders_received() const noexcept { return orders_received_; }

   private:
    GatewayId gw_id_{0};
    ITradeSink* sink_{nullptr};
    uint64_t seq_{0};
    uint64_t orders_received_{0};
    const uint64_t* ext_tick_start_tsc_{nullptr};
    LatencyHistogram* ext_t2t_hist_{nullptr};
};

}  // namespace qt

int main() {
    using namespace qt;
    AsyncLogger::instance().start("", LogLevel::Error, false, -1);
    TscClock::instance().calibrate(25);

    InstrumentRegistry reg;
    InstrumentMeta m{};
    m.exch = Exchange::CFFEX;
    m.asset_class = AssetClass::Future;
    m.code.assign("T2612");
    m.product.assign("T");
    m.price_tick = price_from_double(0.005);
    m.lot_size = 1;
    m.min_order_qty = 1;
    m.max_limit_qty = 100;
    m.vol_scale = 10000;
    m.is_t0 = true;
    m.distinguish_close_today = true;
    m.allow_short = true;
    m.margin_rate = rate_from_double(0.03);
    const InstrumentId id = reg.register_instrument(m);

    EngineConfig ecfg{};
    RiskConfig rcfg{};
    rcfg.enabled = true;
    rcfg.max_orders_per_sec = 0;  // Disable rate throttle during throughput/latency bench
    rcfg.max_cancels_per_sec = 0;
    rcfg.max_cancels_per_day = 0;
    rcfg.max_daily_loss = 0;

    TradingEngine engine;
    engine.init(ecfg, rcfg, &reg, money_from_double(100'000'000.0));

    BenchNullTradeGateway gw;
    GatewayId gw_id = kInvalidGatewayId;
    ITradeSink* tsink = engine.add_trade_gateway("bench_gw", &gw, {}, &gw_id);
    gw.init(gw_id, "", &reg, tsink);

    IMarketSink* msink = engine.add_market_gateway("bench_md", nullptr);

    StrategyConfig sc;
    sc.id = "bench_mm";
    sc.type = "ObiMarketMaker";
    sc.params["code"] = "CFFEX.T2612";
    sc.params["order_lots"] = "1";
    sc.params["max_inventory"] = "5";
    sc.params["min_quote_life_ms"] = "0";
    sc.params["max_cancels_per_day"] = "1000000";
    sc.params["max_daily_loss"] = "0";
    engine.add_strategy(std::make_unique<ObiMarketMaker>(), sc);
    engine.init_strategies();

    ExecEvent ready_ev{};
    ready_ev.type = ExecEventType::GatewayState;
    ready_ev.gateway_id = gw_id;
    ready_ev.gw_state.state = GatewayState::Ready;
    engine.step_exec_event(ready_ev);

    MarketTick tk{};
    tk.inst_id = id;
    tk.exch = Exchange::CFFEX;
    tk.phase = TradingPhase::Continuous;
    tk.depth = 5;
    tk.volume = 10;

    uint64_t cur_tick_start_tsc = 0;
    LatencyHistogram ext_t2t_hist;
    gw.set_external_t2t_probe(&cur_tick_start_tsc, &ext_t2t_hist);

    auto feed_one = [&](uint32_t i) {
        const Price base = price_from_double(106.500) + static_cast<Price>((i % 7) - 3) * m.price_tick;
        tk.seq = i;
        cur_tick_start_tsc = read_tsc();
        tk.recv_tsc = cur_tick_start_tsc;
        tk.last_price = base;
        tk.bid_price0 = base - m.price_tick;
        tk.ask_price0 = base + m.price_tick;
        tk.bid_qty0 = 20 + (i % 15);
        tk.ask_qty0 = 20 + ((i * 3) % 15);
        for (std::size_t l = 0; l < 5; ++l) {
            tk.bid_prices[l] = tk.bid_price0 - static_cast<Price>(l) * m.price_tick;
            tk.ask_prices[l] = tk.ask_price0 + static_cast<Price>(l) * m.price_tick;
            tk.bid_qtys[l] = tk.bid_qty0;
            tk.ask_qtys[l] = tk.ask_qty0;
        }
        msink->on_tick(tk);
        engine.poll_once();
    };

    // Warmup 5,000 ticks
    for (uint32_t i = 0; i < 5000; ++i) feed_one(i);
    ext_t2t_hist.reset();

    // Measured run: 100,000 ticks with heap allocation tracking enabled!
    g_alloc_count.store(0, std::memory_order_relaxed);
    g_track_allocs.store(true, std::memory_order_release);

    constexpr uint32_t kTicks = 100'000;
    for (uint32_t i = 0; i < kTicks; ++i) {
        feed_one(i + 5000);
    }

    g_track_allocs.store(false, std::memory_order_release);
    const uint64_t hot_allocs = g_alloc_count.load(std::memory_order_relaxed);

    std::printf("=== QuantTrader Hot-Path Latency & Allocation Benchmark (%u ticks, QT_ENABLE_TELEMETRY=%d) ===\n",
                kTicks, QT_ENABLE_TELEMETRY);
    std::printf("  Orders dispatched : %lu\n", gw.orders_received());
    std::printf("  Hot-path mallocs  : %lu (target: 0)\n", hot_allocs);
#if QT_ENABLE_TELEMETRY
    std::printf("  %s\n", engine.hist_queue_ns().summary("SPSC_Queue  ").c_str());
    std::printf("  %s\n", engine.hist_strategy_ns().summary("OnTick      ").c_str());
    std::printf("  %s\n", engine.hist_tick_to_trade_ns().summary("TickToTrade ").c_str());
#else
    std::printf("  %s\n", ext_t2t_hist.summary("TickToTrade(ext)").c_str());
#endif

    AsyncLogger::instance().stop();
    return (hot_allocs == 0 && gw.orders_received() > 0) ? 0 : 1;
}
