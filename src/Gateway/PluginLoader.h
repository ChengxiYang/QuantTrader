#pragma once

#include <string>
#include <utility>

#include "Gateway/GatewayPlugin.h"

namespace qt {

class MarketGatewayPlugin {
   public:
    MarketGatewayPlugin() = default;
    ~MarketGatewayPlugin() { reset(); }

    MarketGatewayPlugin(const MarketGatewayPlugin&) = delete;
    MarketGatewayPlugin& operator=(const MarketGatewayPlugin&) = delete;

    MarketGatewayPlugin(MarketGatewayPlugin&& rhs) noexcept
        : dl_handle_(std::exchange(rhs.dl_handle_, nullptr)),
          destroy_fn_(std::exchange(rhs.destroy_fn_, nullptr)),
          gateway_(std::exchange(rhs.gateway_, nullptr)) {}

    MarketGatewayPlugin& operator=(MarketGatewayPlugin&& rhs) noexcept {
        if (this != &rhs) {
            reset();
            dl_handle_ = std::exchange(rhs.dl_handle_, nullptr);
            destroy_fn_ = std::exchange(rhs.destroy_fn_, nullptr);
            gateway_ = std::exchange(rhs.gateway_, nullptr);
        }
        return *this;
    }

    bool load(const std::string& plugin_spec, const std::string& search_dir = "./plugins");
    void reset() noexcept;

    IMarketGateway* get() const noexcept { return gateway_; }
    explicit operator bool() const noexcept { return gateway_ != nullptr; }

   private:
    void*                  dl_handle_{nullptr};
    FnDestroyMarketGateway destroy_fn_{nullptr};
    IMarketGateway*        gateway_{nullptr};
};

class TradeGatewayPlugin {
   public:
    TradeGatewayPlugin() = default;
    ~TradeGatewayPlugin() { reset(); }

    TradeGatewayPlugin(const TradeGatewayPlugin&) = delete;
    TradeGatewayPlugin& operator=(const TradeGatewayPlugin&) = delete;

    TradeGatewayPlugin(TradeGatewayPlugin&& rhs) noexcept
        : dl_handle_(std::exchange(rhs.dl_handle_, nullptr)),
          destroy_fn_(std::exchange(rhs.destroy_fn_, nullptr)),
          gateway_(std::exchange(rhs.gateway_, nullptr)) {}

    TradeGatewayPlugin& operator=(TradeGatewayPlugin&& rhs) noexcept {
        if (this != &rhs) {
            reset();
            dl_handle_ = std::exchange(rhs.dl_handle_, nullptr);
            destroy_fn_ = std::exchange(rhs.destroy_fn_, nullptr);
            gateway_ = std::exchange(rhs.gateway_, nullptr);
        }
        return *this;
    }

    bool load(const std::string& plugin_spec, const std::string& search_dir = "./plugins");
    void reset() noexcept;

    ITradeGateway* get() const noexcept { return gateway_; }
    explicit operator bool() const noexcept { return gateway_ != nullptr; }

   private:
    void*                 dl_handle_{nullptr};
    FnDestroyTradeGateway destroy_fn_{nullptr};
    ITradeGateway*        gateway_{nullptr};
};

}  // namespace qt
