// RootNet (根网) UAPI C++ Spot Equities / ETF Trade Gateway (.so Plugin).
// Implements complete live lifecycle per UAPI_C++使用说明手册 (V26.4.0.0) & RootNetTradeInterface_V2.0.xlsx:
//   - Pre-connect SDK setup (log path/level, TerminalInfo DLL path, host, clientNumber, timeout)
//   - Connect_Ex() & automatic reconnect on OnError()
//   - Dual-layer login: OptLogin (00000000) -> AcctLogin (00100214) -> auto shareholder lookup (00100211)
//   - Real-time execution subscription: SubscriptTrade -> OnSubscriptTrade (Q0800030, returnflag 0..5)
//   - Spot/ETF trading: 00100030 (Limit/Market/Best5/FAK/FOK/ETF Create&Redeem), 00100070 (single & batch cancel)
//   - Deferred cancel support for in-flight orders before contractNum arrives
//   - Full queries & reconciliation: Account (00800140), Positions (00300021), Orders (00800010), Trades (00800030)
//   - Zero-blocking hot path: TradingEngine pushes 64B tasks via lock-free SPSCQueue to dedicated gateway worker thread

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <yaml-cpp/yaml.h>

#include "Common/AsyncLogger.h"
#include "Common/Clock.h"
#include "Common/CpuAffinity.h"
#include "Common/Macros.h"
#include "Common/SPSCQueue.h"
#include "Gateway/Adapters/RootNetProtocol.h"
#include "Gateway/GatewayPlugin.h"

// Include RootNet UAPI headers AFTER QuantTrader headers to isolate its `using namespace std/RootNet`.
#include "UAPIClientApi.h"
#include "UAPIGenericStructure.h"
#include "UAPITrade.h"

namespace qt {

namespace {

// UAPI_C++ manual §3: single instance per process.
std::atomic<bool> g_uapi_instance_active{false};

enum class OutboundKind : uint8_t {
    NewOrder = 0,
    CancelOrder = 1,
    CancelAll = 2,
    QueryAccount = 3,
    QueryPositions = 4,
    QueryOrders = 5,
    QueryTrades = 6,
};

struct alignas(kCacheLineSize) OutboundTask {
    OutboundKind kind{OutboundKind::QueryAccount};
    uint8_t pad_[3]{};
    InstrumentId inst_id{kInvalidInstrumentId};
    union {
        OrderRequest order_req;
        CancelRequest cancel_req;
    };

    OutboundTask() noexcept : order_req{} {}
};
static_assert(std::is_trivially_copyable_v<OutboundTask>, "OutboundTask must be trivially copyable");

enum class PendingReqKind : uint8_t {
    OrderNew = 0,
    OrderCancel = 1,
    CancelAll = 2,
};

struct PendingReq {
    PendingReqKind kind{PendingReqKind::OrderNew};
    OrderId local_id{kInvalidOrderId};
    InstrumentId inst_id{kInvalidInstrumentId};
    Exchange exch{Exchange::Unknown};
    std::string contract_num;
};

struct ContractBinding {
    Exchange exch{Exchange::Unknown};
    InstrumentId inst_id{kInvalidInstrumentId};
    std::string contract_num;
};

void fill_data_package(DataPackage& pkg,
                       const char* func_code,
                       const std::map<std::string, std::string>& fields) {
    pkg.CleartReqMessage();
    pkg.setFunctionCode(func_code);
    for (const auto& kv : fields) {
        pkg.setRequestValue(1, kv.first.c_str(), kv.second);
    }
}

}  // namespace

class RootNetTradeGateway final : public ITradeGateway, public UAPITradeSpi {
   public:
    RootNetTradeGateway() = default;
    ~RootNetTradeGateway() override { stop(); }

    const char* name() const noexcept override { return "RootNetTradeGateway"; }

    GatewayCapabilities capabilities() const noexcept override {
        GatewayCapabilities cap{};
        cap.exchange_mask = exch_bit(Exchange::SSE) | exch_bit(Exchange::SZSE);
        cap.asset_class_mask = asset_bit(AssetClass::Stock) | asset_bit(AssetClass::ETF);
        cap.supports_fak_fok = true;
        cap.supports_cancel_all = true;
        cap.supports_etf_create_redeem = true;
        return cap;
    }

    bool init(GatewayId gateway_id,
              const char* yaml_cfg,
              const InstrumentRegistry* registry,
              ITradeSink* sink) override {
        gateway_id_ = gateway_id;
        registry_ = registry;
        sink_ = sink;
        if (!registry_ || !sink_) return false;

        try {
            if (yaml_cfg && yaml_cfg[0] != '\0') {
                YAML::Node y = YAML::Load(yaml_cfg);
                cfg_.host = y["host"].as<std::string>("");
                cfg_.opt_id = y["opt_id"].as<std::string>("");
                cfg_.opt_pwd = y["opt_pwd"].as<std::string>("");
                cfg_.opt_mode = y["opt_mode"].as<std::string>(cfg_.opt_mode);
                cfg_.branch_id = y["branch_id"].as<std::string>("");
                cfg_.acct_id = y["acct_id"].as<std::string>("");
                cfg_.trade_pwd = y["trade_pwd"].as<std::string>("");
                cfg_.sh_reg_id = y["sh_reg_id"].as<std::string>("");
                cfg_.sz_reg_id = y["sz_reg_id"].as<std::string>("");
                cfg_.currency_id = y["currency_id"].as<std::string>(cfg_.currency_id);
                cfg_.terminal_info = y["terminal_info"].as<std::string>("");
                cfg_.permit_mac = y["permit_mac"].as<std::string>("");
                cfg_.client_id_prefix = y["client_id_prefix"].as<std::string>(cfg_.client_id_prefix);
                cfg_.sender_sub_id = y["sender_sub_id"].as<std::string>(cfg_.sender_sub_id);
                cfg_.router_id = y["router_id"].as<std::string>(cfg_.router_id);
                cfg_.client_number = y["client_number"].as<std::string>("");
                cfg_.log_path = y["log_path"].as<std::string>(cfg_.log_path);
                cfg_.dll_path = y["dll_path"].as<std::string>(cfg_.dll_path);
                cfg_.sz_market_price_strategy =
                    y["sz_market_price_strategy"].as<std::string>(cfg_.sz_market_price_strategy);
                cfg_.ignore_stk_pool = y["ignore_stk_pool"].as<bool>(cfg_.ignore_stk_pool);
                cfg_.async_order = y["async_order"].as<bool>(cfg_.async_order);
                cfg_.async_cancel_action = y["async_cancel_action"].as<bool>(cfg_.async_cancel_action);
                cfg_.perf_log = y["perf_log"].as<bool>(cfg_.perf_log);
                cfg_.auto_reconnect = y["auto_reconnect"].as<bool>(cfg_.auto_reconnect);
                cfg_.log_level = y["log_level"].as<int>(cfg_.log_level);
                cfg_.log_language = y["log_language"].as<int>(cfg_.log_language);
                cfg_.query_timeout_ms = y["query_timeout_ms"].as<int>(cfg_.query_timeout_ms);
                cfg_.reconnect_interval_ms = y["reconnect_interval_ms"].as<int>(cfg_.reconnect_interval_ms);
                cfg_.worker_core = y["worker_core"].as<int>(cfg_.worker_core);
            }
        } catch (const std::exception& ex) {
            QT_LOG_ERROR("RN", "Failed to parse RootNetTradeGateway YAML config: {}", ex.what());
            return false;
        }

        if (cfg_.host.empty() || cfg_.opt_id.empty() || cfg_.acct_id.empty()) {
            QT_LOG_ERROR("RN", "RootNet config missing required fields (host/opt_id/acct_id)");
            return false;
        }

        sh_reg_id_ = cfg_.sh_reg_id;
        sz_reg_id_ = cfg_.sz_reg_id;
        return true;
    }

    bool start() override {
        bool expected = false;
        if (!running_.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            return true;
        }
        bool singleton_exp = false;
        if (!g_uapi_instance_active.compare_exchange_strong(singleton_exp, true, std::memory_order_acq_rel)) {
            running_.store(false, std::memory_order_release);
            QT_LOG_ERROR("RN", "RootNet UAPI supports only ONE instance per process");
            return false;
        }
        owns_singleton_ = true;

        worker_ = std::thread([this]() { worker_loop(); });
        return true;
    }

    void stop() override {
        ready_.store(false, std::memory_order_release);
        transport_disconnected_.store(false, std::memory_order_release);
        bool expected = true;
        if (running_.compare_exchange_strong(expected, false, std::memory_order_acq_rel)) {
            wake_cv_.notify_all();
            if (worker_.joinable()) {
                worker_.join();
            }
        }
        destroy_api();
        if (owns_singleton_) {
            owns_singleton_ = false;
            g_uapi_instance_active.store(false, std::memory_order_release);
        }
    }

    bool is_ready() const noexcept override { return ready_.load(std::memory_order_acquire); }

    // --- Hot-path non-blocking ITradeGateway methods (called on TradingEngine thread) ---

    int send_order(const OrderRequest& req, uint64_t* out_gw_order_id) noexcept override {
        if (out_gw_order_id) *out_gw_order_id = 0;  // Assigned asynchronously upon 00100030 ack
        if (!is_ready()) return -1;
        OutboundTask task{};
        task.kind = OutboundKind::NewOrder;
        task.inst_id = req.inst_id;
        task.order_req = req;
        if (QT_UNLIKELY(!outbound_queue_.try_push(task))) {
            QT_LOG_ERROR("RN", "Outbound queue full dropping order local_id={}", req.local_id);
            return -2;
        }
        wake_cv_.notify_one();
        return 0;
    }

    int cancel_order(const CancelRequest& req) noexcept override {
        if (!is_ready()) return -1;
        OutboundTask task{};
        task.kind = OutboundKind::CancelOrder;
        task.inst_id = req.inst_id;
        task.cancel_req = req;
        if (QT_UNLIKELY(!outbound_queue_.try_push(task))) {
            QT_LOG_ERROR("RN", "Outbound queue full dropping cancel local_id={}", req.local_id);
            return -2;
        }
        wake_cv_.notify_one();
        return 0;
    }

    int cancel_all(InstrumentId inst_id) noexcept override {
        if (!is_ready()) return -1;
        OutboundTask task{};
        task.kind = OutboundKind::CancelAll;
        task.inst_id = inst_id;
        if (QT_UNLIKELY(!outbound_queue_.try_push(task))) return -2;
        wake_cv_.notify_one();
        return 0;
    }

    int query_account() noexcept override { return enqueue_query(OutboundKind::QueryAccount); }
    int query_positions() noexcept override { return enqueue_query(OutboundKind::QueryPositions); }
    int query_orders() noexcept override { return enqueue_query(OutboundKind::QueryOrders); }
    int query_trades() noexcept override { return enqueue_query(OutboundKind::QueryTrades); }

    // --- UAPITradeSpi Callbacks (invoked on UAPI internal network thread) ---

    void OnError(std::string errCode, std::string failInfo, std::string englishFailInfo) override {
        if (!running_.load(std::memory_order_acquire) ||
            suppressing_disconnect_.load(std::memory_order_acquire)) {
            return;
        }
        ready_.store(false, std::memory_order_release);
        transport_disconnected_.store(true, std::memory_order_release);
        QT_LOG_ERROR("RN", "UAPI OnError code={} msg={} en={}", errCode, failInfo, englishFailInfo);
        emit_gateway_state(GatewayState::Disconnected, failInfo.empty() ? errCode : failInfo);
        wake_cv_.notify_all();
    }

    void OnSubscriptTrade(RspSubscriptTrade& subTradeReturn) override {
        if (!running_.load(std::memory_order_acquire) || !sink_) return;
        const uint64_t recv_tsc = read_tsc();

        for (const auto& row : subTradeReturn.RspMessage) {
            const std::string contract_num = rootnet::find_field_ci(row, "contractNum");
            OrderId local_id = resolve_or_bind_local_id(row, contract_num);

            ExecEvent ev{};
            std::string knock_code;
            if (!rootnet::parse_trade_push_row(row, gateway_id_, local_id, registry_, recv_tsc, ev, nullptr,
                                               &knock_code)) {
                continue;
            }

            // Deduplicate fills by exchange knockCode
            if (ev.type == ExecEventType::Trade && !knock_code.empty()) {
                std::lock_guard<std::mutex> lk(state_mtx_);
                if (!seen_knock_codes_.insert(knock_code).second) {
                    continue;
                }
            }

            push_exec_event(ev);

            // If we just learned contractNum for an order with a deferred cancel, schedule cancel on worker_
            if (local_id != kInvalidOrderId && !contract_num.empty() && ev.type == ExecEventType::OrderAck) {
                trigger_deferred_cancel_if_needed(local_id);
            }
        }
    }

    void OnExchangeMessage(DataPackage& rsp) override {
        if (!running_.load(std::memory_order_acquire)) return;
        const int64_t req_id = rsp.getRequestId();
        PendingReq pending{};
        bool found = false;
        {
            std::lock_guard<std::mutex> lk(state_mtx_);
            auto it = pending_reqs_.find(req_id);
            if (it != pending_reqs_.end()) {
                pending = it->second;
                pending_reqs_.erase(it);
                found = true;
            }
        }
        if (!found) {
            return;
        }

        if (pending.kind == PendingReqKind::OrderNew) {
            handle_order_new_response(rsp, pending.local_id, pending.inst_id, pending.exch);
        } else if (pending.kind == PendingReqKind::OrderCancel) {
            handle_cancel_response(rsp, pending.local_id, pending.inst_id, pending.contract_num);
        } else if (pending.kind == PendingReqKind::CancelAll) {
            if (rsp.getSuccessFlag() != 0) {
                QT_LOG_WARN("RN", "CancelAll failed code={} msg={}", rsp.getErrorCode(), rsp.getFailInfo());
            } else if (!rsp.RspMessage.empty()) {
                QT_LOG_INFO("RN", "CancelAll completeNum={} ordersum={}",
                            rootnet::find_field_ci(rsp.RspMessage[0], "completeNum"),
                            rootnet::find_field_ci(rsp.RspMessage[0], "ordersum"));
            }
        }
    }

   private:
    int enqueue_query(OutboundKind k) noexcept {
        if (!is_ready()) return -1;
        OutboundTask task{};
        task.kind = k;
        if (QT_UNLIKELY(!outbound_queue_.try_push(task))) return -2;
        wake_cv_.notify_one();
        return 0;
    }

    // Serializes producer-side writes to TradingEngine's per-gateway SPSCQueue across
    // worker_ and UAPI SPI callback threads while keeping TradingEngine consumer 100% lock-free.
    void push_exec_event(const ExecEvent& ev) noexcept {
        if (!sink_) return;
        std::lock_guard<std::mutex> lk(sink_mtx_);
        sink_->on_exec_event(ev);
    }

    void emit_gateway_state(GatewayState st, const std::string& msg) noexcept {
        if (!sink_) return;
        ExecEvent ev{};
        ev.type = ExecEventType::GatewayState;
        ev.gateway_id = gateway_id_;
        ev.recv_tsc = read_tsc();
        ev.gw_state.state = st;
        copy_cstr(ev.gw_state.msg, msg);
        push_exec_event(ev);
    }

    void destroy_api() noexcept {
        if (api_) {
            if (connected_once_ || api_->IsConnected()) {
                suppressing_disconnect_.store(true, std::memory_order_release);
                api_->DisConnect();
                suppressing_disconnect_.store(false, std::memory_order_release);
                connected_once_ = false;
            }
            api_.reset();
        }
    }

    bool connect_and_initialize() {
        // UAPI_C++ strictly requires ONE UAPIClientApi instance per process lifetime:
        // each newly constructed instance calls RootNetApiImp::CreateLogFile() on first Connect_Ex(),
        // incrementing libRNUAPI.so's process-global 32-slot UCommLog table (recreating >32 times overflows
        // the array and crashes logPoller() inside fwrite). Construct & configure api_ ONCE and reuse it.
        if (!api_) {
            if (!cfg_.log_path.empty()) {
                std::error_code ec;
                std::filesystem::create_directories(cfg_.log_path, ec);
            }

            api_ = std::make_unique<UAPIClientApi>();
            api_->IsRecordPerformaceLog = cfg_.perf_log;
            api_->QUERYTIMEOUT = cfg_.query_timeout_ms;
            api_->LogLanguage = cfg_.log_language;
            if (!cfg_.client_number.empty()) {
                api_->clientNumber = cfg_.client_number;
            }
            if (!cfg_.log_path.empty()) {
                api_->SetLogPaths(cfg_.log_path);
            }
            api_->SetLogLevel(cfg_.log_level);
            if (!cfg_.dll_path.empty()) {
                api_->SetDLLPaths(cfg_.dll_path);
            }
            api_->host = cfg_.host;
        }

        // 1. Connect to UGW only if not already connected (or after a real OnError disconnect).
        const bool was_disconnected = transport_disconnected_.exchange(false, std::memory_order_acq_rel);
        const bool need_connect = !connected_once_ || !api_->IsConnected() || was_disconnected;
        if (need_connect) {
            if (connected_once_) {
                suppressing_disconnect_.store(true, std::memory_order_release);
                api_->DisConnect();
                suppressing_disconnect_.store(false, std::memory_order_release);
                connected_once_ = false;
            }
            const std::string conn_err = api_->Connect_Ex();
            if (!conn_err.empty() || !api_->IsConnected()) {
                QT_LOG_ERROR("RN", "Connect_Ex({}) failed: {}", cfg_.host,
                             conn_err.empty() ? api_->GetConnectFailInfo() : conn_err);
                return false;
            }
            connected_once_ = true;
            transport_disconnected_.store(false, std::memory_order_release);
            // IMPORTANT: RootNetApiImp::RegisterTradeSpi dereferences internal trade & sub Service pointers
            // without null checks, so RegisterTradeSpi MUST be called AFTER Connect_Ex() succeeds.
            api_->RegisterTradeSpi(this);
            emit_gateway_state(GatewayState::Connected, "UGW connected");
            QT_LOG_INFO("RN", "Connected to RootNet UGW: {}", cfg_.host);

            // Standard UAPI ReqOptLogin/ReqAcctLogin/ReqSubscriptTrade/DataPackage do NOT auto-encrypt;
            // encrypt passwords using the passkey/algorithm negotiated during Connect_Ex() (per demo/DemoPerf.cpp).
            wire_cfg_ = cfg_;
            if (!cfg_.opt_pwd.empty()) {
                const std::string enc = api_->GetEncryptPwd(cfg_.opt_pwd);
                wire_cfg_.opt_pwd = enc.empty() ? cfg_.opt_pwd : enc;
            }
            if (!cfg_.trade_pwd.empty()) {
                const std::string enc = api_->GetEncryptPwd(cfg_.trade_pwd);
                wire_cfg_.trade_pwd = enc.empty() ? cfg_.trade_pwd : enc;
            }
        }

        // 2. Operator login (00000190 via UAPI OptLogin)
        ReqOptLogin req_opt;
        req_opt.SetOptId(wire_cfg_.opt_id);
        req_opt.SetOptPwd(wire_cfg_.opt_pwd);
        req_opt.SetOptMode(wire_cfg_.opt_mode);
        RspOptLogin rsp_opt = api_->OptLogin(req_opt);
        if (rsp_opt.getSuccessFlag() != 0) {
            QT_LOG_ERROR("RN", "OptLogin failed code={} msg={} en={}", rsp_opt.getErrorCode(),
                         rsp_opt.getFailInfo(), rsp_opt.getEnglishFailInfo());
            return false;
        }
        QT_LOG_INFO("RN", "OptLogin succeeded (opt_id={})", wire_cfg_.opt_id);

        // 3. Fund account login (00100211 via UAPI AcctLogin)
        ReqAcctLogin req_acct;
        req_acct.SetAcctId(wire_cfg_.acct_id);
        req_acct.SetTradePwd(wire_cfg_.trade_pwd);
        if (!wire_cfg_.terminal_info.empty()) {
            req_acct.SetTerminalInfo(wire_cfg_.terminal_info);
        }
        RspAcctLogin rsp_acct = api_->AcctLogin(req_acct);
        if (rsp_acct.getSuccessFlag() != 0) {
            QT_LOG_ERROR("RN", "AcctLogin failed code={} msg={} en={}", rsp_acct.getErrorCode(),
                         rsp_acct.getFailInfo(), rsp_acct.getEnglishFailInfo());
            return false;
        }
        QT_LOG_INFO("RN", "AcctLogin succeeded (acct_id={})", wire_cfg_.acct_id);

        // 4. Auto-discover SSE/SZSE shareholder regId via 00100211 if omitted in YAML
        if (sh_reg_id_.empty() || sz_reg_id_.empty()) {
            fetch_shareholder_ids();
        }

        // 5. Subscribe real-time trade & order status pushes (Q0001001 / Q0800030)
        ReqSubscriptTrade req_sub;
        req_sub.SetSubType("101");  // 101 = subscribe
        req_sub.SetSubFlag("0");
        req_sub.SetAcctId(wire_cfg_.acct_id);
        req_sub.SetTradePwd(wire_cfg_.trade_pwd);
        req_sub.SetClientId("ALL");
        req_sub.SetSenderSubId(wire_cfg_.sender_sub_id);
        req_sub.SetRouterId(wire_cfg_.router_id);
        req_sub.SetOptId(wire_cfg_.opt_id);
        req_sub.SetOptPwd(wire_cfg_.opt_pwd);
        req_sub.SetOptMode(wire_cfg_.opt_mode);
        RspSubscriptTrade rsp_sub = api_->SubscriptTrade(req_sub);
        if (rsp_sub.getSuccessFlag() != 0) {
            QT_LOG_ERROR("RN", "SubscriptTrade failed code={} msg={} en={}", rsp_sub.getErrorCode(),
                         rsp_sub.getFailInfo(), rsp_sub.getEnglishFailInfo());
            return false;
        }
        QT_LOG_INFO("RN", "SubscriptTrade succeeded (sender_sub_id={})", wire_cfg_.sender_sub_id);

        // 6. Initial state reconciliation BEFORE opening trading gate
        do_query_account();
        do_query_positions();
        do_query_orders();
        do_query_trades();

        // Guard against stop() or OnError() firing mid-initialization
        if (!running_.load(std::memory_order_acquire) ||
            transport_disconnected_.load(std::memory_order_acquire) ||
            !api_->IsConnected()) {
            return false;
        }
        ready_.store(true, std::memory_order_release);
        emit_gateway_state(GatewayState::Ready, "RootNetTradeGateway ready");
        QT_LOG_INFO("RN", "RootNetTradeGateway READY (sh_reg={}, sz_reg={})", sh_reg_id_, sz_reg_id_);
        return true;
    }

    void fetch_shareholder_ids() {
        DataPackage pkg;
        std::map<std::string, std::string> f;
        f["optId"] = wire_cfg_.opt_id;
        f["optPwd"] = wire_cfg_.opt_pwd;
        f["optMode"] = wire_cfg_.opt_mode;
        f["acctId"] = wire_cfg_.acct_id;
        f["tradePwd"] = wire_cfg_.trade_pwd;
        if (!wire_cfg_.terminal_info.empty()) f["terminalInfo"] = wire_cfg_.terminal_info;
        if (!wire_cfg_.permit_mac.empty()) f["permitMac"] = wire_cfg_.permit_mac;
        fill_data_package(pkg, rootnet::kFuncCustLoginRegs, f);

        api_->ExchangeMessage(pkg, true);
        if (pkg.getSuccessFlag() != 0) {
            QT_LOG_WARN("RN", "00100211 shareholder query failed code={} msg={}", pkg.getErrorCode(),
                        pkg.getFailInfo());
            return;
        }
        for (const auto& row : pkg.RspMessage) {
            const std::string exch = rootnet::find_field_ci(row, "exchId");
            const std::string reg = rootnet::find_field_ci(row, "regId");
            const std::string match_num = rootnet::find_field_ci(row, "regmatchnum");
            const bool is_primary = (match_num.empty() || match_num == "0");
            if (reg.empty()) continue;
            if (exch == "0" && (sh_reg_id_.empty() || is_primary)) {
                sh_reg_id_ = reg;
            } else if (exch == "1" && (sz_reg_id_.empty() || is_primary)) {
                sz_reg_id_ = reg;
            }
        }
    }

    void worker_loop() {
        set_current_thread_name("qt_rn_gw");
        if (cfg_.worker_core >= 0) {
            pin_current_thread(cfg_.worker_core);
        }

        bool first_attempt = true;
        while (running_.load(std::memory_order_acquire)) {
            // Unified initial bootstrap & runtime disconnect/login recovery
            if (!ready_.load(std::memory_order_acquire) ||
                transport_disconnected_.load(std::memory_order_acquire)) {
                if (!first_attempt) {
                    if (!cfg_.auto_reconnect) {
                        return;
                    }
                    wait_interruptible_ms(cfg_.reconnect_interval_ms);
                    if (!running_.load(std::memory_order_acquire)) break;
                }
                first_attempt = false;

                if (!connect_and_initialize() && !cfg_.auto_reconnect) {
                    emit_gateway_state(GatewayState::Disconnected, "Initial connect failed");
                    return;
                }
                continue;
            }

            // Drain deferred cancels triggered when contractNum arrived on SPI thread
            std::size_t processed = 0;
            if (has_deferred_cancels_.load(std::memory_order_acquire)) {
                std::vector<CancelRequest> ready_cancels;
                {
                    std::lock_guard<std::mutex> lk(state_mtx_);
                    ready_cancels.swap(ready_deferred_cancels_);
                    has_deferred_cancels_.store(false, std::memory_order_release);
                }
                for (const auto& creq : ready_cancels) {
                    do_cancel_order(creq);
                    ++processed;
                }
            }

            // Drain outbound tasks from TradingEngine SPSCQueue
            while (processed < 256) {
                OutboundTask* task = outbound_queue_.front();
                if (!task) break;
                OutboundTask copy = *task;
                outbound_queue_.pop();
                process_outbound_task(copy);
                ++processed;
            }

            if (processed == 0) {
                std::unique_lock<std::mutex> lk(wake_mtx_);
                wake_cv_.wait_for(lk, std::chrono::microseconds(200), [this]() {
                    return !running_.load(std::memory_order_acquire) ||
                           !ready_.load(std::memory_order_acquire) ||
                           transport_disconnected_.load(std::memory_order_acquire) ||
                           has_deferred_cancels_.load(std::memory_order_acquire) ||
                           !outbound_queue_.empty();
                });
            }
        }
    }

    void wait_interruptible_ms(int ms) {
        std::unique_lock<std::mutex> lk(wake_mtx_);
        wake_cv_.wait_for(lk, std::chrono::milliseconds(ms),
                          [this]() { return !running_.load(std::memory_order_acquire); });
    }

    void process_outbound_task(const OutboundTask& task) {
        if (!api_ || !is_ready()) return;
        switch (task.kind) {
            case OutboundKind::NewOrder:
                do_send_order(task.order_req);
                break;
            case OutboundKind::CancelOrder:
                do_cancel_order(task.cancel_req);
                break;
            case OutboundKind::CancelAll:
                do_cancel_all(task.inst_id);
                break;
            case OutboundKind::QueryAccount:
                do_query_account();
                break;
            case OutboundKind::QueryPositions:
                do_query_positions();
                break;
            case OutboundKind::QueryOrders:
                do_query_orders();
                break;
            case OutboundKind::QueryTrades:
                do_query_trades();
                break;
        }
    }

    void do_send_order(const OrderRequest& req) {
        const InstrumentMeta* meta = registry_->get(req.inst_id);
        if (!meta || (meta->exch != Exchange::SSE && meta->exch != Exchange::SZSE)) {
            emit_order_reject(req.local_id, req.inst_id, "Unsupported instrument/exchange");
            return;
        }

        const std::string& reg_id = (meta->exch == Exchange::SSE) ? sh_reg_id_ : sz_reg_id_;
        const auto fields = rootnet::build_new_order_fields(wire_cfg_, req, *meta, reg_id);
        DataPackage pkg;
        fill_data_package(pkg, rootnet::kFuncNormalOrder, fields);

        if (cfg_.async_order) {
            std::string immediate_err;
            {
                // Hold state_mtx_ across ExchangeMessage(false) + map insert so OnExchangeMessage cannot race!
                std::lock_guard<std::mutex> lk(state_mtx_);
                api_->ExchangeMessage(pkg, false);
                const int64_t req_id = pkg.getRequestId();
                if (pkg.getSuccessFlag() != 0 && req_id == 0) {
                    immediate_err = pkg.getErrorCode() + ":" + pkg.getFailInfo();
                } else {
                    pending_reqs_[req_id] =
                        PendingReq{PendingReqKind::OrderNew, req.local_id, req.inst_id, meta->exch, ""};
                }
            }
            if (!immediate_err.empty()) {
                emit_order_reject(req.local_id, req.inst_id, immediate_err);
            }
        } else {
            api_->ExchangeMessage(pkg, true);
            handle_order_new_response(pkg, req.local_id, req.inst_id, meta->exch);
        }
    }

    void handle_order_new_response(DataPackage& rsp, OrderId local_id, InstrumentId inst_id, Exchange exch) {
        if (rsp.getSuccessFlag() != 0 || rsp.RspMessage.empty()) {
            const std::string err = rsp.getErrorCode() + ":" + rsp.getFailInfo();
            QT_LOG_WARN("RN", "OrderNew rejected local_id={} err={}", local_id, err);
            emit_order_reject(local_id, inst_id, err);
            return;
        }

        const std::string contract_num = rootnet::find_field_ci(rsp.RspMessage[0], "contractNum");
        const uint64_t gw_oid = rootnet::string_id_to_u64(contract_num);
        if (!contract_num.empty()) {
            std::lock_guard<std::mutex> lk(state_mtx_);
            local_to_contract_[local_id] = ContractBinding{exch, inst_id, contract_num};
            contract_to_local_[contract_num] = local_id;
        }

        if (sink_) {
            ExecEvent ev{};
            ev.type = ExecEventType::OrderAck;
            ev.gateway_id = gateway_id_;
            ev.recv_tsc = read_tsc();
            ev.order.local_id = local_id;
            ev.order.gateway_order_id = gw_oid;
            ev.order.inst_id = inst_id;
            ev.order.status = OrderStatus::New;
            push_exec_event(ev);
        }

        if (!contract_num.empty()) {
            trigger_deferred_cancel_if_needed(local_id);
        }
    }

    void do_cancel_order(const CancelRequest& req) {
        ContractBinding binding{};
        bool found = false;
        {
            std::lock_guard<std::mutex> lk(state_mtx_);
            auto it = local_to_contract_.find(req.local_id);
            if (it != local_to_contract_.end() && !it->second.contract_num.empty()) {
                binding = it->second;
                found = true;
            } else {
                // Order still in-flight (contractNum not yet assigned): defer cancel until ack arrives!
                deferred_cancels_.insert(req.local_id);
            }
        }
        if (!found) {
            QT_LOG_DEBUG("RN", "Deferred cancel for in-flight local_id={}", req.local_id);
            return;
        }
        send_cancel_with_contract(req.local_id, binding.inst_id, binding.exch, binding.contract_num);
    }

    void trigger_deferred_cancel_if_needed(OrderId local_id) {
        bool notify = false;
        {
            std::lock_guard<std::mutex> lk(state_mtx_);
            if (deferred_cancels_.erase(local_id) > 0) {
                auto it = local_to_contract_.find(local_id);
                if (it != local_to_contract_.end() && !it->second.contract_num.empty()) {
                    CancelRequest creq{};
                    creq.local_id = local_id;
                    creq.inst_id = it->second.inst_id;
                    creq.gateway_id = gateway_id_;
                    ready_deferred_cancels_.push_back(creq);
                    has_deferred_cancels_.store(true, std::memory_order_release);
                    notify = true;
                }
            }
        }
        if (notify) {
            wake_cv_.notify_one();
        }
    }

    void send_cancel_with_contract(OrderId local_id,
                                   InstrumentId inst_id,
                                   Exchange exch,
                                   const std::string& contract_num) {
        const auto fields = rootnet::build_cancel_order_fields(wire_cfg_, exch, contract_num);
        DataPackage pkg;
        fill_data_package(pkg, rootnet::kFuncCancelOrder, fields);

        if (cfg_.async_order) {
            std::string immediate_err;
            {
                std::lock_guard<std::mutex> lk(state_mtx_);
                api_->ExchangeMessage(pkg, false);
                const int64_t req_id = pkg.getRequestId();
                if (pkg.getSuccessFlag() != 0 && req_id == 0) {
                    immediate_err = pkg.getErrorCode() + ":" + pkg.getFailInfo();
                } else {
                    pending_reqs_[req_id] =
                        PendingReq{PendingReqKind::OrderCancel, local_id, inst_id, exch, contract_num};
                }
            }
            if (!immediate_err.empty()) {
                emit_cancel_reject(local_id, inst_id, contract_num, immediate_err);
            }
        } else {
            api_->ExchangeMessage(pkg, true);
            handle_cancel_response(pkg, local_id, inst_id, contract_num);
        }
    }

    void handle_cancel_response(DataPackage& rsp,
                                OrderId local_id,
                                InstrumentId inst_id,
                                const std::string& contract_num) {
        if (rsp.getSuccessFlag() != 0) {
            const std::string err = rsp.getErrorCode() + ":" + rsp.getFailInfo();
            QT_LOG_WARN("RN", "Cancel rejected local_id={} contract={} err={}", local_id, contract_num, err);
            emit_cancel_reject(local_id, inst_id, contract_num, err);
        }
        // Successful cancel confirmation arrives via Q0800030 push (returnflag 3/4).
    }

    void do_cancel_all(InstrumentId inst_id) {
        const InstrumentMeta* meta = (inst_id != kInvalidInstrumentId) ? registry_->get(inst_id) : nullptr;
        const auto fields = rootnet::build_cancel_all_fields(wire_cfg_, meta);
        DataPackage pkg;
        fill_data_package(pkg, rootnet::kFuncCancelOrder, fields);

        if (cfg_.async_order) {
            std::lock_guard<std::mutex> lk(state_mtx_);
            api_->ExchangeMessage(pkg, false);
            const int64_t req_id = pkg.getRequestId();
            if (req_id != 0) {
                pending_reqs_[req_id] = PendingReq{PendingReqKind::CancelAll, kInvalidOrderId, inst_id,
                                                   meta ? meta->exch : Exchange::Unknown, ""};
            }
        } else {
            api_->ExchangeMessage(pkg, true);
            if (rsp_ok(pkg)) {
                QT_LOG_INFO("RN", "CancelAll succeeded inst_id={}", inst_id);
            } else {
                QT_LOG_WARN("RN", "CancelAll failed code={} msg={}", pkg.getErrorCode(), pkg.getFailInfo());
            }
        }
    }

    static bool rsp_ok(DataPackage& pkg) { return pkg.getSuccessFlag() == 0; }

    void do_query_account() {
        DataPackage pkg;
        std::map<std::string, std::string> f;
        f["optId"] = wire_cfg_.opt_id;
        f["optPwd"] = wire_cfg_.opt_pwd;
        f["optMode"] = wire_cfg_.opt_mode;
        f["currencyId"] = wire_cfg_.currency_id;
        f["acctId"] = wire_cfg_.acct_id;
        f["tradePwd"] = wire_cfg_.trade_pwd;
        f["maxRowNum"] = "100";
        f["packNum"] = "1";
        fill_data_package(pkg, rootnet::kFuncQueryAccount, f);

        api_->ExchangeMessage(pkg, true);
        if (pkg.getSuccessFlag() != 0) {
            QT_LOG_WARN("RN", "QueryAccount (00800140) failed code={} msg={}", pkg.getErrorCode(), pkg.getFailInfo());
            return;
        }
        const uint64_t tsc = read_tsc();
        for (const auto& row : pkg.RspMessage) {
            ExecEvent ev{};
            if (rootnet::parse_account_row(row, gateway_id_, tsc, ev)) {
                push_exec_event(ev);
                QT_LOG_INFO("RN", "Account synced: avail={:.2f} equity={:.2f} frozen={:.2f}",
                            money_to_double(ev.account.available_cash),
                            money_to_double(ev.account.total_equity),
                            money_to_double(ev.account.margin_used));
                break;
            }
        }
    }

    void do_query_positions() {
        DataPackage pkg;
        std::map<std::string, std::string> f;
        f["optId"] = wire_cfg_.opt_id;
        f["optPwd"] = wire_cfg_.opt_pwd;
        f["optMode"] = wire_cfg_.opt_mode;
        f["acctId"] = wire_cfg_.acct_id;
        f["tradePwd"] = wire_cfg_.trade_pwd;
        fill_data_package(pkg, rootnet::kFuncQueryPosition, f);

        api_->ExchangeMessage(pkg, true);
        if (pkg.getSuccessFlag() != 0) {
            QT_LOG_WARN("RN", "QueryPositions (00300021) failed code={} msg={}", pkg.getErrorCode(), pkg.getFailInfo());
            return;
        }
        const uint64_t tsc = read_tsc();
        std::size_t synced = 0;
        for (const auto& row : pkg.RspMessage) {
            ExecEvent ev{};
            if (rootnet::parse_position_row(row, gateway_id_, registry_, tsc, ev)) {
                push_exec_event(ev);
                ++synced;
            }
        }
        QT_LOG_INFO("RN", "Positions synced: {} instruments", synced);
    }

    void do_query_orders() {
        constexpr int kPageSize = 500;
        int pack_num = 1;
        std::size_t total = 0;

        while (running_.load(std::memory_order_acquire)) {
            DataPackage pkg;
            std::map<std::string, std::string> f;
            f["optId"] = wire_cfg_.opt_id;
            f["optPwd"] = wire_cfg_.opt_pwd;
            f["optMode"] = wire_cfg_.opt_mode;
            f["acctId"] = wire_cfg_.acct_id;
            f["tradePwd"] = wire_cfg_.trade_pwd;
            f["withdrawFlag"] = "F";  // Original orders only
            f["maxRowNum"] = std::to_string(kPageSize);
            f["packNum"] = std::to_string(pack_num);
            fill_data_package(pkg, rootnet::kFuncQueryOrder, f);

            api_->ExchangeMessage(pkg, true);
            if (pkg.getSuccessFlag() != 0) {
                QT_LOG_WARN("RN", "QueryOrders (00800010) page {} failed code={} msg={}", pack_num,
                            pkg.getErrorCode(), pkg.getFailInfo());
                break;
            }
            const std::size_t n = pkg.RspMessage.size();
            const uint64_t tsc = read_tsc();
            for (const auto& row : pkg.RspMessage) {
                const std::string contract_num = rootnet::find_field_ci(row, "contractNum");
                const OrderId local_id = resolve_or_bind_local_id(row, contract_num);
                if (local_id != kInvalidOrderId && sink_) {
                    ExecEvent ev{};
                    ev.type = ExecEventType::OrderStatus;
                    ev.gateway_id = gateway_id_;
                    ev.recv_tsc = tsc;
                    ev.order.local_id = local_id;
                    ev.order.gateway_order_id = rootnet::string_id_to_u64(contract_num);
                    const Exchange ex = rootnet::rn_exchid_to_exchange(rootnet::find_field_ci(row, "exchId"));
                    ev.order.inst_id = registry_->find_by_exch_code(ex, rootnet::find_field_ci(row, "stkId"));
                    ev.order.status = rootnet::map_rn_status_id(rootnet::find_field_ci(row, "statusId"));
                    ev.order.filled_qty = rootnet::parse_i64(rootnet::find_field_ci(row, "knockQty"), 0);
                    ev.order.canceled_qty = rootnet::parse_i64(rootnet::find_field_ci(row, "withdrawQty"), 0);
                    push_exec_event(ev);
                }
                ++total;
            }
            if (static_cast<int>(n) < kPageSize) break;
            ++pack_num;
        }
        QT_LOG_INFO("RN", "Orders queried: {} rows", total);
    }

    void do_query_trades() {
        constexpr int kPageSize = 500;
        int pack_num = 1;
        std::size_t total = 0;

        while (running_.load(std::memory_order_acquire)) {
            DataPackage pkg;
            std::map<std::string, std::string> f;
            f["optId"] = wire_cfg_.opt_id;
            f["optPwd"] = wire_cfg_.opt_pwd;
            f["optMode"] = wire_cfg_.opt_mode;
            f["acctId"] = wire_cfg_.acct_id;
            f["tradePwd"] = wire_cfg_.trade_pwd;
            f["withdrawFlag"] = "N";  // Non-cancel fills only
            f["maxRowNum"] = std::to_string(kPageSize);
            f["packNum"] = std::to_string(pack_num);
            fill_data_package(pkg, rootnet::kFuncQueryTrade, f);

            api_->ExchangeMessage(pkg, true);
            if (pkg.getSuccessFlag() != 0) {
                QT_LOG_WARN("RN", "QueryTrades (00800030) page {} failed code={} msg={}", pack_num,
                            pkg.getErrorCode(), pkg.getFailInfo());
                break;
            }
            const std::size_t n = pkg.RspMessage.size();
            const uint64_t tsc = read_tsc();
            for (const auto& row : pkg.RspMessage) {
                const std::string knock_code = rootnet::find_field_ci(row, "knockCode");
                const std::string contract_num = rootnet::find_field_ci(row, "contractNum");
                const OrderId local_id = resolve_or_bind_local_id(row, contract_num);

                bool is_new = true;
                if (!knock_code.empty()) {
                    std::lock_guard<std::mutex> lk(state_mtx_);
                    is_new = seen_knock_codes_.insert(knock_code).second;
                }

                // Emit missed fills for orders belonging to this session (e.g. after reconnect)
                if (is_new && local_id != kInvalidOrderId && sink_) {
                    const Qty kqty = rootnet::parse_i64(rootnet::find_field_ci(row, "knockQty"), 0);
                    if (kqty > 0) {
                        ExecEvent ev{};
                        ev.type = ExecEventType::Trade;
                        ev.gateway_id = gateway_id_;
                        ev.recv_tsc = tsc;
                        ev.trade.trade_id = rootnet::string_id_to_u64(knock_code);
                        ev.trade.local_id = local_id;
                        ev.trade.gateway_order_id = rootnet::string_id_to_u64(contract_num);
                        const Exchange ex = rootnet::rn_exchid_to_exchange(rootnet::find_field_ci(row, "exchId"));
                        ev.trade.inst_id = registry_->find_by_exch_code(ex, rootnet::find_field_ci(row, "stkId"));
                        ev.trade.price =
                            price_from_double(rootnet::parse_double(rootnet::find_field_ci(row, "knockPrice"), 0.0));
                        ev.trade.qty = kqty;
                        ev.trade.exch_time_ns = wall_now_ns();
                        ev.trade.recv_tsc = tsc;
                        push_exec_event(ev);
                    }
                }
                ++total;
            }
            if (static_cast<int>(n) < kPageSize) break;
            ++pack_num;
        }
        QT_LOG_INFO("RN", "Trades queried: {} rows", total);
    }

    OrderId resolve_or_bind_local_id(const std::map<std::string, std::string>& row,
                                     const std::string& contract_num) {
        {
            std::lock_guard<std::mutex> lk(state_mtx_);
            if (!contract_num.empty()) {
                auto it = contract_to_local_.find(contract_num);
                if (it != contract_to_local_.end()) return it->second;
            }
        }
        // Fallback: parse ClientId / ordersourceid tag "<prefix>_<local_id>"
        std::string tag = rootnet::find_field_ci(row, "ClientId");
        if (tag.empty()) tag = rootnet::find_field_ci(row, "ordersourceid");
        const OrderId parsed = rootnet::parse_local_id_from_tag(cfg_.client_id_prefix, tag);
        if (parsed != kInvalidOrderId && !contract_num.empty()) {
            const Exchange ex = rootnet::rn_exchid_to_exchange(rootnet::find_field_ci(row, "exchId"));
            const InstrumentId inst_id =
                registry_ ? registry_->find_by_exch_code(ex, rootnet::find_field_ci(row, "stkId"))
                          : kInvalidInstrumentId;
            std::lock_guard<std::mutex> lk(state_mtx_);
            contract_to_local_[contract_num] = parsed;
            local_to_contract_[parsed] = ContractBinding{ex, inst_id, contract_num};
        }
        return parsed;
    }

    void emit_order_reject(OrderId local_id, InstrumentId inst_id, const std::string& msg) noexcept {
        if (!sink_) return;
        ExecEvent ev{};
        ev.type = ExecEventType::OrderReject;
        ev.gateway_id = gateway_id_;
        ev.recv_tsc = read_tsc();
        ev.order.local_id = local_id;
        ev.order.inst_id = inst_id;
        ev.order.status = OrderStatus::Rejected;
        ev.order.reason = RejectReason::ExchangeRejected;
        copy_cstr(ev.order.msg, msg);
        push_exec_event(ev);
    }

    void emit_cancel_reject(OrderId local_id,
                            InstrumentId inst_id,
                            const std::string& contract_num,
                            const std::string& msg) noexcept {
        if (!sink_) return;
        ExecEvent ev{};
        ev.type = ExecEventType::CancelReject;
        ev.gateway_id = gateway_id_;
        ev.recv_tsc = read_tsc();
        ev.order.local_id = local_id;
        ev.order.gateway_order_id = rootnet::string_id_to_u64(contract_num);
        ev.order.inst_id = inst_id;
        ev.order.reason = RejectReason::ExchangeRejected;
        copy_cstr(ev.order.msg, msg);
        push_exec_event(ev);
    }

    GatewayId gateway_id_{kInvalidGatewayId};
    const InstrumentRegistry* registry_{nullptr};
    ITradeSink* sink_{nullptr};
    rootnet::RootNetConfig cfg_{};
    rootnet::RootNetConfig wire_cfg_{};
    std::string sh_reg_id_;
    std::string sz_reg_id_;

    std::unique_ptr<UAPIClientApi> api_;
    bool owns_singleton_{false};
    bool connected_once_{false};

    SPSCQueue<OutboundTask, 4096> outbound_queue_;
    std::atomic<bool> running_{false};
    std::atomic<bool> ready_{false};
    std::atomic<bool> transport_disconnected_{false};
    std::atomic<bool> suppressing_disconnect_{false};
    std::atomic<bool> has_deferred_cancels_{false};

    std::mutex wake_mtx_;
    std::condition_variable wake_cv_;
    std::thread worker_;

    std::mutex sink_mtx_;
    std::mutex state_mtx_;
    std::unordered_map<int64_t, PendingReq> pending_reqs_;
    std::unordered_map<OrderId, ContractBinding> local_to_contract_;
    std::unordered_map<std::string, OrderId> contract_to_local_;
    std::unordered_set<OrderId> deferred_cancels_;
    std::vector<CancelRequest> ready_deferred_cancels_;
    std::unordered_set<std::string> seen_knock_codes_;
};

}  // namespace qt

QT_EXPORT_TRADE_GATEWAY(qt::RootNetTradeGateway)
