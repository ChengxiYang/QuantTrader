#pragma once

#include <cstdint>

#include "Core/Instrument.h"
#include "Core/Order.h"

namespace qt {

struct GatewayCapabilities {
    uint32_t exchange_mask{0};     // bitmask of (1u << static_cast<uint8_t>(Exchange))
    uint32_t asset_class_mask{0};  // bitmask of (1u << static_cast<uint8_t>(AssetClass))
    bool     supports_fak_fok{true};
    bool     supports_cancel_all{false};
    bool     supports_etf_create_redeem{false};

    inline bool supports(Exchange e) const noexcept {
        return exchange_mask == 0 || ((exchange_mask & (1U << static_cast<uint8_t>(e))) != 0);
    }
    inline bool supports(AssetClass a) const noexcept {
        return asset_class_mask == 0 || ((asset_class_mask & (1U << static_cast<uint8_t>(a))) != 0);
    }
};

constexpr uint32_t exch_bit(Exchange e) noexcept { return 1U << static_cast<uint8_t>(e); }
constexpr uint32_t asset_bit(AssetClass a) noexcept { return 1U << static_cast<uint8_t>(a); }

// Callback sink supplied to each ITradeGateway instance.
// Backed by a dedicated per-gateway SPSCQueue<ExecEvent> so gateway threads NEVER touch Engine/Strategy state.
class ITradeSink {
   public:
    virtual ~ITradeSink() = default;
    virtual void on_exec_event(const ExecEvent& ev) noexcept = 0;
};

// Dynamic plugin interface for downstream trading gateways
// (A-share/ETF XTP/OES/ATP, Futures CTP/CTP-Mini/REM/FEMAS, or Mock).
class ITradeGateway {
   public:
    virtual ~ITradeGateway() = default;

    virtual const char* name() const noexcept = 0;
    virtual GatewayCapabilities capabilities() const noexcept = 0;

    virtual bool init(GatewayId gateway_id,
                      const char* yaml_cfg,
                      const InstrumentRegistry* registry,
                      ITradeSink* sink) = 0;

    virtual bool start() = 0;
    virtual void stop() = 0;
    virtual bool is_ready() const noexcept = 0;

    // Synchronous order submission; returns 0 on wire accept, negative error code on immediate failure.
    // If gateway assigns a synchronous order ID (like XTP InsertOrder), write to *out_gw_order_id.
    virtual int send_order(const OrderRequest& req, uint64_t* out_gw_order_id) noexcept = 0;

    // Synchronous cancel submission; returns 0 on accept, negative on immediate failure.
    virtual int cancel_order(const CancelRequest& req) noexcept = 0;

    virtual int cancel_all(InstrumentId /*inst_id*/) noexcept { return -1; }
    virtual int query_positions() noexcept { return 0; }
    virtual int query_account() noexcept { return 0; }
    virtual int query_orders() noexcept { return 0; }
    virtual int query_trades() noexcept { return 0; }
};

}  // namespace qt
