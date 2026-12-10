#pragma once

#include <cstdint>

#include "Gateway/IMarketGateway.h"
#include "Gateway/ITradeGateway.h"

namespace qt {

inline constexpr uint32_t kGatewayPluginApiVersion = 1;

using FnPluginApiVersion     = uint32_t (*)();
using FnCreateMarketGateway  = IMarketGateway* (*)();
using FnDestroyMarketGateway = void (*)(IMarketGateway*);
using FnCreateTradeGateway   = ITradeGateway* (*)();
using FnDestroyTradeGateway  = void (*)(ITradeGateway*);

}  // namespace qt

#define QT_PLUGIN_EXPORT __attribute__((visibility("default")))

#define QT_EXPORT_MARKET_GATEWAY(ClassName)                                      \
    extern "C" {                                                                 \
    QT_PLUGIN_EXPORT uint32_t qt_plugin_api_version() {                          \
        return ::qt::kGatewayPluginApiVersion;                                   \
    }                                                                            \
    QT_PLUGIN_EXPORT ::qt::IMarketGateway* qt_create_market_gateway() {          \
        return new ClassName();                                                  \
    }                                                                            \
    QT_PLUGIN_EXPORT void qt_destroy_market_gateway(::qt::IMarketGateway* gw) {  \
        delete gw;                                                               \
    }                                                                            \
    }

#define QT_EXPORT_TRADE_GATEWAY(ClassName)                                       \
    extern "C" {                                                                 \
    QT_PLUGIN_EXPORT uint32_t qt_plugin_api_version() {                          \
        return ::qt::kGatewayPluginApiVersion;                                   \
    }                                                                            \
    QT_PLUGIN_EXPORT ::qt::ITradeGateway* qt_create_trade_gateway() {            \
        return new ClassName();                                                  \
    }                                                                            \
    QT_PLUGIN_EXPORT void qt_destroy_trade_gateway(::qt::ITradeGateway* gw) {    \
        delete gw;                                                               \
    }                                                                            \
    }
