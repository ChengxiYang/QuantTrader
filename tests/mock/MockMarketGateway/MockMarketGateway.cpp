// High-Fidelity Multi-Asset Mock Market Gateway (.so Plugin).
// Supports:
//   - "synthetic": asymmetric OBI orderbook + correlated multi-leg prices (exercises MM, IndexArbi, CalendarArbi)
//   - "csv": replays sample_ticks.csv into int64_t MarketTick structs

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <yaml-cpp/yaml.h>

#include "Common/Clock.h"
#include "Common/CpuAffinity.h"
#include "Gateway/GatewayPlugin.h"

namespace qt {

class MockMarketGateway final : public IMarketGateway {
   public:
    ~MockMarketGateway() override { stop(); }

    const char* name() const noexcept override { return "MockMarketGateway"; }

    bool init(const char* yaml_cfg,
              const InstrumentRegistry* registry,
              IMarketSink* sink) override {
        registry_ = registry;
        sink_ = sink;
        if (!registry_ || !sink_) return false;

        try {
            if (yaml_cfg && yaml_cfg[0] != '\0') {
                YAML::Node cfg = YAML::Load(yaml_cfg);
                mode_ = cfg["mode"].as<std::string>("synthetic");
                interval_ms_ = std::max(1, cfg["interval_ms"].as<int>(50));
                volatility_ = cfg["volatility"].as<double>(0.0012);
                seed_ = cfg["seed"].as<uint32_t>(42);
                csv_path_ = cfg["csv_path"].as<std::string>("");
                pin_core_ = cfg["pin_core"].as<int>(-1);

                if (const auto& px_map = cfg["prices"]; px_map && px_map.IsMap()) {
                    for (auto it = px_map.begin(); it != px_map.end(); ++it) {
                        const InstrumentId id = registry_->find_by_symbol(it->first.as<std::string>());
                        if (id != kInvalidInstrumentId) {
                            init_prices_[id] = price_from_double(it->second.as<double>());
                        }
                    }
                }
            }
        } catch (...) {
            return false;
        }
        return true;
    }

    bool subscribe(InstrumentId inst_id) override {
        std::lock_guard<std::mutex> lk(sub_mtx_);
        if (std::find(subs_.begin(), subs_.end(), inst_id) == subs_.end()) {
            subs_.push_back(inst_id);
        }
        return true;
    }

    bool start() override {
        bool expected = false;
        if (!running_.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            return true;
        }
        worker_ = std::thread([this]() { run_loop(); });
        return true;
    }

    void stop() override {
        bool expected = true;
        if (!running_.compare_exchange_strong(expected, false, std::memory_order_acq_rel)) {
            return;
        }
        if (worker_.joinable()) {
            worker_.join();
        }
    }

   private:
    void run_loop() {
        set_current_thread_name("qt_md_mock");
        if (pin_core_ >= 0) pin_current_thread(pin_core_);

        if (mode_ == "csv" && !csv_path_.empty()) {
            run_csv_replay();
        } else {
            run_synthetic();
        }
    }

    void run_synthetic() {
        std::mt19937_64 rng(seed_);
        std::normal_distribution<double> norm(0.0, 1.0);
        std::uniform_int_distribution<int64_t> qty_dist(2, 40);
        std::uniform_real_distribution<double> skew_dist(-0.85, 0.85);

        std::unordered_map<InstrumentId, double> cur_px;
        std::unordered_map<InstrumentId, Qty> cum_vol;
        uint32_t seq = 0;

        while (running_.load(std::memory_order_acquire)) {
            std::vector<InstrumentId> snap;
            {
                std::lock_guard<std::mutex> lk(sub_mtx_);
                snap = subs_;
            }

            // Shared market factor for realistic cross-asset correlation + idiosyncratic noise for arbi signals
            const double common_shock = norm(rng) * volatility_;

            for (InstrumentId id : snap) {
                const InstrumentMeta* meta = registry_->get(id);
                if (!meta) continue;

                auto it = cur_px.find(id);
                if (it == cur_px.end()) {
                    const auto pit = init_prices_.find(id);
                    const double p0 = (pit != init_prices_.end() && pit->second > 0)
                                          ? price_to_double(pit->second)
                                          : (meta->is_future() ? 4000.0 : 4.0);
                    it = cur_px.emplace(id, p0).first;
                }

                const double idio = norm(rng) * volatility_ * 0.7;
                it->second = std::max(price_to_double(meta->price_tick) * 10.0,
                                      it->second * (1.0 + common_shock + idio));

                const Price tick_sz = meta->price_tick > 0 ? meta->price_tick : 100;
                const Price last_px = std::max(tick_sz * 5, round_to_tick(price_from_double(it->second), tick_sz));
                const Price bid1 = last_px - tick_sz;
                const Price ask1 = last_px + tick_sz;

                // Generate asymmetric depth so OBI varies across [-0.85, +0.85]
                const double obi_bias = skew_dist(rng);
                const Qty base_lot = meta->is_future() ? 1 : meta->lot_size;

                MarketTick tk{};
                tk.inst_id = id;
                tk.exch = meta->exch;
                tk.phase = TradingPhase::Continuous;
                tk.seq = ++seq;
                tk.recv_tsc = read_tsc();
                tk.exch_time_ns = wall_now_ns();
                tk.last_price = last_px;
                tk.iopv = meta->is_etf() ? last_px : 0;
                tk.bid_price0 = bid1;
                tk.ask_price0 = ask1;
                tk.depth = 5;

                for (std::size_t lvl = 0; lvl < 5; ++lvl) {
                    const int64_t raw_q = qty_dist(rng);
                    const int64_t bq = std::max<int64_t>(1, static_cast<int64_t>(raw_q * (1.0 + obi_bias))) * base_lot;
                    const int64_t aq = std::max<int64_t>(1, static_cast<int64_t>(raw_q * (1.0 - obi_bias))) * base_lot;
                    tk.bid_prices[lvl] = std::max(tick_sz, bid1 - static_cast<Price>(lvl) * tick_sz);
                    tk.ask_prices[lvl] = ask1 + static_cast<Price>(lvl) * tick_sz;
                    tk.bid_qtys[lvl] = bq;
                    tk.ask_qtys[lvl] = aq;
                }
                tk.bid_qty0 = tk.bid_qtys[0];
                tk.ask_qty0 = tk.ask_qtys[0];
                tk.volume = base_lot * (1 + (seq % 5));
                cum_vol[id] += tk.volume;
                tk.total_volume = cum_vol[id];
                tk.turnover = calc_notional(last_px, tk.total_volume, meta->vol_scale);

                sink_->on_tick(tk);
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(interval_ms_));
        }
    }

    void run_csv_replay() {
        std::ifstream ifs(csv_path_);
        if (!ifs.is_open()) return;
        std::string line;
        std::getline(ifs, line);  // skip header
        uint32_t seq = 0;

        while (running_.load(std::memory_order_acquire) && std::getline(ifs, line)) {
            if (line.empty()) continue;
            std::vector<std::string> cols;
            std::stringstream ss(line);
            std::string cell;
            while (std::getline(ss, cell, ',')) cols.push_back(cell);
            if (cols.size() < 18) continue;

            const Exchange ex = exchange_from_string(cols[0]);
            const InstrumentId id = registry_->find_by_exch_code(ex, cols[1]);
            if (id == kInvalidInstrumentId) continue;

            MarketTick tk{};
            tk.inst_id = id;
            tk.exch = ex;
            tk.phase = TradingPhase::Continuous;
            tk.seq = ++seq;
            tk.recv_tsc = read_tsc();
            tk.exch_time_ns = encode_exchange_time_ns(
                static_cast<uint32_t>(std::stoul(cols[2])),
                static_cast<uint32_t>(std::stoul(cols[3])));
            tk.last_price = price_from_double(std::stod(cols[5]));
            tk.volume = std::stoll(cols[10]);
            tk.total_volume = std::stoll(cols[11]);
            tk.bid_price0 = price_from_double(std::stod(cols[14]));
            tk.bid_qty0 = std::stoll(cols[15]);
            tk.ask_price0 = price_from_double(std::stod(cols[16]));
            tk.ask_qty0 = std::stoll(cols[17]);
            tk.bid_prices[0] = tk.bid_price0;
            tk.bid_qtys[0] = tk.bid_qty0;
            tk.ask_prices[0] = tk.ask_price0;
            tk.ask_qtys[0] = tk.ask_qty0;
            tk.depth = 1;

            sink_->on_tick(tk);
            std::this_thread::sleep_for(std::chrono::milliseconds(interval_ms_));
        }
    }

    const InstrumentRegistry* registry_{nullptr};
    IMarketSink* sink_{nullptr};
    std::string mode_{"synthetic"};
    std::string csv_path_;
    int interval_ms_{50};
    double volatility_{0.0012};
    uint32_t seed_{42};
    int pin_core_{-1};

    std::unordered_map<InstrumentId, Price> init_prices_;
    std::mutex sub_mtx_;
    std::vector<InstrumentId> subs_;
    std::atomic<bool> running_{false};
    std::thread worker_;
};

}  // namespace qt

QT_EXPORT_MARKET_GATEWAY(qt::MockMarketGateway)
