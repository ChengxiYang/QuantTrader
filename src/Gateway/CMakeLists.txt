add_library(qt_gateway STATIC
    GatewayPlugin.h
    IMarketGateway.h
    ITradeGateway.h
    PluginLoader.cpp
    PluginLoader.h
)

target_include_directories(qt_gateway PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(qt_gateway PUBLIC
    qt_core
    qt_common
)
set_target_properties(qt_gateway PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${QT_LIB_DIR}"
)

# Extension skeleton for China Futures Gateways (CTP / CTP-Mini / REM / FEMAS)
add_library(FuturesGatewayStub SHARED
    Adapters/FuturesGatewayStub.cpp
)
target_link_libraries(FuturesGatewayStub PRIVATE qt_core qt_common)
set_target_properties(FuturesGatewayStub PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${QT_PLUG_DIR}"
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)

# Optional XTP Cash/ETF Trade Gateway skeleton (auto-enabled when deps/xtp/include/xtp_trader_api.h exists)
if(QT_BUILD_XTP)
    add_library(XtpTradeGateway SHARED
        Adapters/XtpTradeGateway.cpp
    )
    target_include_directories(XtpTradeGateway SYSTEM PRIVATE "${XTP_SDK_DIR}/include")
    target_link_libraries(XtpTradeGateway PRIVATE qt_core qt_common)
    set_target_properties(XtpTradeGateway PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${QT_PLUG_DIR}"
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )
endif()
