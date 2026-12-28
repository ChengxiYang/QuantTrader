A. 项目目标与架构设计

    搭建一个支持 A 股股票、ETF、期货（中金所及商品期货）的高频低延时交易策略系统，能高效运行做市、套利等高频策略。

    分阶段路线：
    step 1. 低延时技术底座，保持项目各模块职责清晰，代码简洁（已完成）
    step 2. 上游实时行情接收，下游交易柜台接入（已实现根网 RootNet 现货/ETF 实盘交易柜台插件 libRootNetTradeGateway.so，并预留 XTP/期货扩展骨架）
    step 3. 策略计算引擎，以及做市与套利策略初步实现（已内置 3 个高频策略并完成核心状态机加固）
    step 4. 回测系统搭建，具备历史行情数据回测与实盘行情数据测试能力，能评估每种策略收益与风险表现（已搭建同源无未来函数回测引擎）
    step 5. 在测试环境持续迭代策略

    当前架构要点（C++17 / Linux）：
    1. 六层单向无环模块划分：
       - src/Common/   : 低延时基础设施（64B 对齐无锁 SPSCQueue、绑核/SCHED_FIFO/mlockall、rdtsc 校准时钟与纳秒延迟直方图、每线程无锁 SPSC 异步日志、异步信号安全处理）
       - src/Core/     : 全链路 int64_t 定点数类型系统（kPriceScale = 10000，精度 0.0001 元；零浮点误差）、64B 对齐热/冷分离 MarketTick/L2Order/L2Trade/Order/Trade、稠密整数 InstrumentId 合约注册表、YAML 配置加载
       - src/Gateway/  : 上游行情（IMarketGateway）与下游柜台（ITradeGateway）统一 C ABI 动态库 .so 插件接口、RAII 插件加载器（PluginLoader）、根网现货/ETF 交易柜台完整插件（RootNetTradeGateway + RootNetProtocol）、以及 XtpTradeGateway / FuturesGatewayStub 扩展骨架
       - src/Engine/   : 单线程无锁 Actor 交易核心（TradingEngine）、65536 槽位预分配订单池（OrderManager）、多空/今昨仓/T+1/T+0 乐观冻结仓位引擎（PositionManager）、国内合规事前风控（PreTradeRiskEngine：事前 STP 自成交防范、A 股 2% 价格笼子、涨跌停/价位/整手校验、胖手指、单调时钟流控与报撤比、Kill-Switch）、L2 逐笔订单簿重建（L2OrderBook）
       - src/Strategy/ : 静态内置高频策略（零 .so 间接开销）：ObiMarketMaker（OBI 做市）、IndexCashCarryArbi（股指期现套利）、CalendarSpreadArbi（跨期套利）
       - src/App/      : 顶层进程入口（QuantApp + main），严格保证初始化顺序与逆序优雅退出
       - tests/        : 高保真 .so 模拟插件（MockMarketGateway / MockTradeGateway）、复用 TradingEngine 的无未来函数回测器（QuantBacktest）、GTest 单元测试与端到端 Tick-to-Trade 微秒级零分配基准测试

    2. 核心低延时机制：
       - 每路行情源与每路交易柜台各自独占独立无锁 SPSC 队列，单隔离核 TradingEngine 线程优先排空执行回报队列、再消费行情队列，策略与 OMS/风控全单线程执行（热路径零锁、零堆分配、零磁盘 I/O）。
       - 多柜台按交易所自动路由（如 SSE/SZSE 现货柜台与 CFFEX/SHFE/INE/DCE/CZCE 期货柜台同进程并存），支撑跨市场期现套利。


B. 编译构建

    1. 环境与第三方库依赖（Linux + GCC）：
       - 编译器与构建工具：GCC（支持 C++17，已验证 GCC 15.2）、CMake >= 3.16
       - Ubuntu / Debian 一键安装命令：
         sudo apt install -y g++ cmake libyaml-cpp-dev libfmt-dev rapidjson-dev libgtest-dev
       - RedHat / RHEL 9（含 Rocky / AlmaLinux / CentOS Stream 9）安装命令：
         # 1) 启用 CRB 与 EPEL 仓库（RHEL 官方订阅）：
         sudo subscription-manager repos --enable codeready-builder-for-rhel-9-$(arch)-rpms
         sudo dnf install -y https://dl.fedoraproject.org/pub/epel/epel-release-latest-9.noarch.rpm
         #    若为 Rocky / AlmaLinux / CentOS Stream 9，则改用：
         #    sudo dnf config-manager --set-enabled crb && sudo dnf install -y epel-release
         # 2) 安装全部依赖包：
         sudo dnf install -y yaml-cpp-devel fmt-devel rapidjson-devel gtest-devel
       - RHEL 8 与离线机房说明：
         # RHEL 8 需启用 codeready-builder-for-rhel-8 / powertools 及 epel-release-latest-8；
         # 建议安装 gcc-toolset-13（scl enable gcc-toolset-13 bash），且需保证 fmt >= 8.0（源码编译或升级）。
         # 若在无外网机房采用自编译依赖目录（如 /opt/qt_deps），构建时加 -DCMAKE_PREFIX_PATH=/opt/qt_deps；
         # 跳过单元测试可不装 gtest 并加 -DBUILD_TESTING=OFF。

       (1) 必需第三方运行时动态库（.so，ldd 实际链接）：
           - yaml-cpp (libyaml-cpp.so.0.8，Ubuntu: libyaml-cpp-dev / RHEL: yaml-cpp-devel)
             用途：解析主配置文件 config/*.yaml、instruments.yaml 及 Mock 插件 YAML 参数（src/Core/ConfigLoader.cpp、InstrumentRegistry.cpp、Mock*Gateway）。
           - fmt (libfmt.so.10，要求 >= 8.0，Ubuntu: libfmt-dev / RHEL: fmt-devel)
             用途：异步日志 AsyncLogger 热路径定长零分配格式化（fmt::format_to_n）与 LatencyHistogram 统计摘要（src/Common/）。

       (2) 编译期 / 静态链接第三方库（无运行时 .so 依赖）：
           - RapidJSON (纯头文件 Header-only，Ubuntu: rapidjson-dev / RHEL: rapidjson-devel)
             用途：解析 config/commodities.json 与 config/contracts.json 合约元数据（src/Core/InstrumentRegistry.cpp）。
           - GoogleTest / GTest (静态库 libgtest.a / libgtest_main.a，Ubuntu: libgtest-dev / RHEL: gtest-devel)
             用途：仅用于构建 tests/ 下的单元测试可执行程序 qt_unit_tests，不影响主程序 QuantTrader / QuantBacktest。

       (3) 日志库说明（无第三方日志动态库依赖）：
           - 项目已移除旧版 spdlog 与 zstd 依赖，改用自研每线程无锁 SPSC 异步日志（src/Common/AsyncLogger.{h,cpp}），仅依赖 libfmt.so 做定长格式化与标准 C I/O 落盘。

       (4) 可选第三方柜台 / 行情源 SDK 动态库（统一按厂商分目录存放于 deps/<vendor>/{include,lib}）：
           - 根网交易柜台 SDK (deps/rootnet/include/ + deps/rootnet/lib/，CMake 变量：ROOTNET_SDK_DIR)
             说明：检测到 deps/rootnet/include/UAPIClientApi.h 与 deps/rootnet/lib/libRNUAPI.so 时自动启用 libRootNetTradeGateway.so 编译（QT_BUILD_ROOTNET=ON），并将 libRNUAPI.so、libTerminalInfoAPI.so、libkcc.so、libHsFutuSystemInfo.so、libLinuxDataCollect.so、libcrypto.so.6 自动拷贝至 bin/plugins/rootnet/（RPATH=$ORIGIN:$ORIGIN/rootnet）。
             注意（OpenSSL 1.1 运行时依赖）：根网 libRNUAPI.so 链接了 libssl.so.1.1 / libcrypto.so.1.1。在 RHEL 9 / AlmaLinux 9 生产机上请安装 compat-openssl11（sudo dnf install -y compat-openssl11），或将 libssl.so.1.1 / libcrypto.so.1.1 放入 bin/plugins/rootnet/；编译链接阶段因启用 -Wl,--allow-shlib-undefined，在 OpenSSL 3 开发机上亦可直接编译通过。
           - XTP SDK (deps/xtp/include/xtp_*.h + deps/xtp/lib/libxtptraderapi.so，CMake 变量：XTP_SDK_DIR)
             说明：检测到 deps/xtp/ 下存在 XTP SDK 时自动启用 libXtpTradeGateway.so 扩展骨架编译（QT_BUILD_XTP=ON）。未来接入 CTP/REM/FEMAS 等柜台或行情 SDK 亦按 deps/<vendor>/{include,lib} 隔离存放并在各自插件 .so 中封装。

       (5) Linux 系统基础库（glibc / libstdc++ 自带，无需额外安装）：
           - libstdc++.so.6、libc.so.6（含 pthread 线程、dlopen/dlsym 插件加载、backtrace 崩溃回溯）、libm.so.6、libgcc_s.so.1。

    2. 标准 Release 构建（默认启用 -O3 -march=native -Wall -Wextra -Wpedantic -Werror，且默认关闭进程内延时打点 QT_ENABLE_TELEMETRY=OFF）：
       cmake -B build -DCMAKE_BUILD_TYPE=Release
       cmake --build build -j$(nproc)

       # 如需在 Release 压测/剖析时启用引擎内分段延时统计（Queue / Strategy_OnTick / Tick_To_Trade）：
       cmake -B build -DCMAKE_BUILD_TYPE=Release -DQT_ENABLE_TELEMETRY=ON
       cmake --build build -j$(nproc)

    3. Debug 与内存/线程安全检查构建（可选）：
       # AddressSanitizer + UBSan
       cmake -B build_asan -DCMAKE_BUILD_TYPE=Debug -DQT_ENABLE_ASAN=ON
       cmake --build build_asan -j$(nproc)

       # ThreadSanitizer
       cmake -B build_tsan -DCMAKE_BUILD_TYPE=Debug -DQT_ENABLE_TSAN=ON
       cmake --build build_tsan -j$(nproc)

    4. 构建产物目录（以 Release 为例，位于 build/out/Release/）：
       - bin/QuantTrader                     : 主交易引擎可执行文件（构建后自动拷贝 config/* 至 bin/）
       - bin/QuantBacktest                   : 同源历史行情回测可执行文件
       - bin/qt_unit_tests                   : GTest 单元测试程序
       - bin/bench_tick_to_trade             : 端到端微秒级延时与零堆分配压测程序
       - bin/plugins/libMockMarketGateway.so : 模拟行情 .so 插件（支持非对称 OBI 合成与 CSV 回放）
       - bin/plugins/libMockTradeGateway.so   : 模拟交易柜台 .so 插件（支持 A 股 T+1 / ETF T+0 / 期货多空今昨仓）
       - bin/plugins/libRootNetTradeGateway.so: 根网 UAPI A 股/ETF 实盘交易柜台 .so 插件（QT_BUILD_ROOTNET=ON 时生成，依赖库位于 bin/plugins/rootnet/）
       - bin/plugins/libFuturesGatewayStub.so : 期货柜台扩展骨架 .so 插件（供接入 CTP/REM/FEMAS）
       - bin/plugins/libXtpTradeGateway.so    : XTP 现货/ETF 柜台扩展骨架 .so 插件（QT_BUILD_XTP=ON 时生成）


C. 项目配置

    配置文件统一位于 config/ 目录（编译后自动复制到 build/out/<BuildType>/bin/）：

    1. 合约静态元数据：
       - config/commodities.json : 品种级参数（asset_class: Stock/ETF/Future、pricetick、volscale、lotstick、is_t0、allow_short、distinguish_close_today、开/平/平今费率、印花税率、保证金比例）
       - config/contracts.json   : 具体合约定义（交易所、合约代码、最大/最小下单量等）
       - 亦支持在主配置 basefiles.instruments 指定统一的 instruments.yaml

    2. 预置主配置文件：
       - config/config.yaml               : 上交所 510300 ETF OBI 做市（Mock 通道）
       - config/config_hft_mm.yaml        : 中金所 T2612 国债期货 OBI 高频做市
       - config/config_arbi_cffex.yaml    : 中金所 IF2612 + SSE 510300 期现套利（演示 SSE/SZSE + CFFEX 双交易柜台插件自动路由）
       - config/config_arbi_calendar.yaml : 中金所 IF2612 / IF2703 跨期套利（远月挂单 + 近月 FAK 对冲）
       - config/config_rootnet.yaml       : 根网（RootNet UAPI）A 股现货 / ETF 交易柜台配置示例
       - config/sample_ticks.csv          : 示例 Tick 历史行情 CSV 数据

    3. 主 YAML 配置核心字段说明：
       - basefiles       : 指定 commodity / contract（或 instruments）路径
       - log             : 异步日志文件路径、级别（debug/info/warn/error/off）、控制台输出开关及独立绑核 pin_core
       - engine          : 核心交易线程配置（core_id 隔离核编号、busy_spin 忙等轮询、realtime_prio SCHED_FIFO、lock_memory mlockall、telemetry_interval_sec 延时统计输出周期，仅在 QT_ENABLE_TELEMETRY=ON 时生效，Release 默认编译期裁剪）
       - risk            : 事前风控参数（enable_stp 事前自成交防范、enable_price_collar 与 price_collar_bps A 股 2% 价格笼子、enforce_lot_size 整手校验、max_order_qty/max_order_notional 胖手指上限、max_orders_per_sec/max_cancels_per_sec/max_cancels_per_day/max_cancel_ratio_pct 流控与报撤比、max_daily_loss 全局熔断）
       - market_gateways : 上游行情 .so 插件列表（id、plugin 名称或路径、active、插件专属参数）
       - trade_gateways  : 下游柜台 .so 插件列表（id、plugin、active、exchanges 路由交易所白名单、账户参数）
       - strategies      : 内置策略实例列表（id、type: ObiMarketMaker / IndexCashCarryArbi / CalendarSpreadArbi、active、params）


D. 启动运行

    进入运行目录：
    cd build/out/Release/bin

    1. 启动主交易引擎（QuantTrader）：
       # 参数说明：-c <配置文件>  -p <插件目录，默认 ./plugins>  -t <可选自动运行秒数，0 表示持续运行至 Ctrl+C>
       ./QuantTrader -c ./config.yaml
       ./QuantTrader -c ./config_hft_mm.yaml
       ./QuantTrader -c ./config_arbi_cffex.yaml
       ./QuantTrader -c ./config_arbi_calendar.yaml
       ./QuantTrader -c ./config_rootnet.yaml       # 根网现货/ETF 实盘或 UAT 柜台（需先填写账号参数）

       # 快速试运行 5 秒后自动优雅退出并输出端到端延迟直方图：
       ./QuantTrader -c ./config_arbi_cffex.yaml -t 5

    2. 运行历史行情回测（QuantBacktest）：
       ./QuantBacktest -c ./config.yaml -d ./sample_ticks.csv

    3. 运行全量单元测试与微秒级零分配延时基准（项目根目录）：
       ctest --test-dir build --output-on-failure -V

       # 单独执行热路径延迟与零分配基准测试：
       ./build/out/Release/bin/bench_tick_to_trade
