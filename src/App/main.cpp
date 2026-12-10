#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "App/QuantApp.h"

namespace {

void print_usage(const char* argv0) {
    std::printf(
        "QuantTrader - Ultra-Low-Latency Multi-Asset HFT Engine\n"
        "Usage: %s [options]\n"
        "  -c, --config <path>      YAML configuration file (default: ./config.yaml)\n"
        "  -p, --plugins <dir>      Gateway .so plugins directory (default: ./plugins)\n"
        "  -t, --seconds <n>        Optional auto-exit after N seconds (0 = run until SIGINT/SIGTERM)\n"
        "  -h, --help               Show this help\n",
        argv0);
}

}  // namespace

int main(int argc, char* argv[]) {
    std::string config_path = "./config.yaml";
    std::string plugin_dir = "./plugins";
    int max_run_sec = 0;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-h") == 0 || std::strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        }
        if ((std::strcmp(argv[i], "-c") == 0 || std::strcmp(argv[i], "--config") == 0) && i + 1 < argc) {
            config_path = argv[++i];
        } else if ((std::strcmp(argv[i], "-p") == 0 || std::strcmp(argv[i], "--plugins") == 0) && i + 1 < argc) {
            plugin_dir = argv[++i];
        } else if ((std::strcmp(argv[i], "-t") == 0 || std::strcmp(argv[i], "--seconds") == 0) && i + 1 < argc) {
            max_run_sec = std::atoi(argv[++i]);
        }
    }

    qt::QuantApp app;
    if (!app.init(config_path, plugin_dir)) {
        return 1;
    }
    if (!app.start()) {
        return 1;
    }
    app.run_until_stop(max_run_sec);
    return 0;
}
