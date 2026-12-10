add_library(qt_engine STATIC
    IStrategy.h
    L2OrderBook.h
    OrderManager.cpp
    OrderManager.h
    PositionManager.cpp
    PositionManager.h
    PreTradeRiskEngine.cpp
    PreTradeRiskEngine.h
    TradingEngine.cpp
    TradingEngine.h
)

target_include_directories(qt_engine PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(qt_engine PUBLIC
    qt_gateway
    qt_core
    qt_common
)
set_target_properties(qt_engine PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${QT_LIB_DIR}"
)
