#include "Gateway/PluginLoader.h"

#include <dlfcn.h>

#include <filesystem>
#include <vector>

#include "Common/AsyncLogger.h"

namespace qt {

namespace {

std::string resolve_plugin_path(const std::string& spec, const std::string& search_dir) {
    namespace fs = std::filesystem;
    if (fs::exists(spec)) {
        return spec;
    }
    const std::string lib_name = (spec.rfind("lib", 0) == 0 ? spec : "lib" + spec) +
                                 (spec.size() >= 3 && spec.substr(spec.size() - 3) == ".so" ? "" : ".so");
    std::vector<fs::path> candidates = {
        fs::path(search_dir) / spec,
        fs::path(search_dir) / lib_name,
        fs::path("./") / lib_name,
        fs::path("./plugins") / lib_name,
    };
    for (const auto& c : candidates) {
        if (fs::exists(c)) {
            return c.string();
        }
    }
    return spec;
}

bool check_api_version(void* handle, const std::string& path) {
    auto fn_ver = reinterpret_cast<FnPluginApiVersion>(::dlsym(handle, "qt_plugin_api_version"));
    if (!fn_ver) {
        QT_LOG_ERROR("PLUGIN", "Plugin {} missing qt_plugin_api_version", path);
        return false;
    }
    const uint32_t ver = fn_ver();
    if (ver != kGatewayPluginApiVersion) {
        QT_LOG_ERROR("PLUGIN", "Plugin {} ABI version mismatch: got {}, expected {}",
                     path, ver, kGatewayPluginApiVersion);
        return false;
    }
    return true;
}

}  // namespace

bool MarketGatewayPlugin::load(const std::string& plugin_spec, const std::string& search_dir) {
    reset();
    const std::string path = resolve_plugin_path(plugin_spec, search_dir);
    void* handle = ::dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        QT_LOG_ERROR("PLUGIN", "dlopen failed for {}: {}", path, ::dlerror());
        return false;
    }
    if (!check_api_version(handle, path)) {
        ::dlclose(handle);
        return false;
    }
    auto create_fn = reinterpret_cast<FnCreateMarketGateway>(::dlsym(handle, "qt_create_market_gateway"));
    auto destroy_fn = reinterpret_cast<FnDestroyMarketGateway>(::dlsym(handle, "qt_destroy_market_gateway"));
    if (!create_fn || !destroy_fn) {
        QT_LOG_ERROR("PLUGIN", "Plugin {} missing market gateway factory symbols", path);
        ::dlclose(handle);
        return false;
    }
    IMarketGateway* gw = create_fn();
    if (!gw) {
        QT_LOG_ERROR("PLUGIN", "Plugin {} qt_create_market_gateway returned null", path);
        ::dlclose(handle);
        return false;
    }
    dl_handle_ = handle;
    destroy_fn_ = destroy_fn;
    gateway_ = gw;
    return true;
}

void MarketGatewayPlugin::reset() noexcept {
    if (gateway_) {
        gateway_->stop();
        if (destroy_fn_) {
            destroy_fn_(gateway_);
        }
        gateway_ = nullptr;
    }
    destroy_fn_ = nullptr;
    if (dl_handle_) {
        ::dlclose(dl_handle_);
        dl_handle_ = nullptr;
    }
}

bool TradeGatewayPlugin::load(const std::string& plugin_spec, const std::string& search_dir) {
    reset();
    const std::string path = resolve_plugin_path(plugin_spec, search_dir);
    void* handle = ::dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        QT_LOG_ERROR("PLUGIN", "dlopen failed for {}: {}", path, ::dlerror());
        return false;
    }
    if (!check_api_version(handle, path)) {
        ::dlclose(handle);
        return false;
    }
    auto create_fn = reinterpret_cast<FnCreateTradeGateway>(::dlsym(handle, "qt_create_trade_gateway"));
    auto destroy_fn = reinterpret_cast<FnDestroyTradeGateway>(::dlsym(handle, "qt_destroy_trade_gateway"));
    if (!create_fn || !destroy_fn) {
        QT_LOG_ERROR("PLUGIN", "Plugin {} missing trade gateway factory symbols", path);
        ::dlclose(handle);
        return false;
    }
    ITradeGateway* gw = create_fn();
    if (!gw) {
        QT_LOG_ERROR("PLUGIN", "Plugin {} qt_create_trade_gateway returned null", path);
        ::dlclose(handle);
        return false;
    }
    dl_handle_ = handle;
    destroy_fn_ = destroy_fn;
    gateway_ = gw;
    return true;
}

void TradeGatewayPlugin::reset() noexcept {
    if (gateway_) {
        gateway_->stop();
        if (destroy_fn_) {
            destroy_fn_(gateway_);
        }
        gateway_ = nullptr;
    }
    destroy_fn_ = nullptr;
    if (dl_handle_) {
        ::dlclose(dl_handle_);
        dl_handle_ = nullptr;
    }
}

}  // namespace qt
