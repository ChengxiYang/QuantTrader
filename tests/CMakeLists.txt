# --- Mock Gateway .so Plugins ---
add_library(MockMarketGateway SHARED
    mock/MockMarketGateway/MockMarketGateway.cpp
)
target_link_libraries(MockMarketGateway PRIVATE qt_core qt_common ${QT_YAML_TARGET})
set_target_properties(MockMarketGateway PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${QT_PLUG_DIR}"
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)

add_library(MockTradeGateway SHARED
    mock/MockTradeGateway/MockTradeGateway.cpp
)
target_link_libraries(MockTradeGateway PRIVATE qt_core qt_common ${QT_YAML_TARGET})
set_target_properties(MockTradeGateway PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${QT_PLUG_DIR}"
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)

# --- Unified Zero-Lookahead Backtest Engine & Runner ---
add_library(qt_backtest STATIC
    backtest/BacktestEngine.cpp
    backtest/BacktestEngine.h
)
target_include_directories(qt_backtest PUBLIC "${CMAKE_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/backtest")
target_link_libraries(qt_backtest PUBLIC qt_strategy qt_engine qt_core qt_common)

add_executable(QuantBacktest backtest/main.cpp)
target_link_libraries(QuantBacktest PRIVATE qt_backtest)
set_target_properties(QuantBacktest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${QT_BIN_DIR}"
    ENABLE_EXPORTS ON
)

# --- Microsecond Latency & Zero-Allocation Benchmark ---
add_executable(bench_tick_to_trade bench/BenchTickToTrade.cpp)
target_link_libraries(bench_tick_to_trade PRIVATE qt_strategy qt_engine qt_core qt_common)
set_target_properties(bench_tick_to_trade PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${QT_BIN_DIR}"
)
add_test(NAME BenchTickToTradeZeroAlloc COMMAND bench_tick_to_trade)

# --- GTest Unit Tests ---
find_package(GTest REQUIRED)
add_executable(qt_unit_tests
    unit/TestCoreAndCommon.cpp
    unit/TestEngineAndRisk.cpp
    unit/TestStrategiesAndBacktest.cpp
    unit/TestRootNetGateway.cpp
)
target_link_libraries(qt_unit_tests PRIVATE
    qt_backtest
    qt_strategy
    qt_engine
    qt_gateway
    qt_core
    qt_common
    GTest::gtest
    GTest::gtest_main
    ${CMAKE_DL_LIBS}
)
target_compile_definitions(qt_unit_tests PRIVATE
    QT_TEST_PLUGIN_DIR="${QT_PLUG_DIR}"
)
if(TARGET XtpTradeGateway)
    target_compile_definitions(qt_unit_tests PRIVATE QT_TEST_HAS_XTP=1)
    add_dependencies(qt_unit_tests XtpTradeGateway)
endif()
if(TARGET RootNetTradeGateway)
    target_compile_definitions(qt_unit_tests PRIVATE QT_TEST_HAS_ROOTNET=1)
    add_dependencies(qt_unit_tests RootNetTradeGateway)
endif()
add_dependencies(qt_unit_tests MockMarketGateway MockTradeGateway FuturesGatewayStub)
set_target_properties(qt_unit_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${QT_BIN_DIR}"
    ENABLE_EXPORTS ON
)
add_test(NAME QuantTraderUnitTests COMMAND qt_unit_tests)
