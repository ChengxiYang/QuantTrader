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

# RootNet (根网) UAPI Spot Equities / ETF Trade Gateway (.so plugin)
if(QT_BUILD_ROOTNET)
    add_library(RootNetTradeGateway SHARED
        Adapters/RootNetTradeGateway.cpp
        Adapters/RootNetProtocol.h
    )
    target_include_directories(RootNetTradeGateway SYSTEM PRIVATE "${ROOTNET_SDK_DIR}/include")
    target_link_libraries(RootNetTradeGateway PRIVATE
        qt_core
        qt_common
        ${QT_YAML_TARGET}
        "${ROOTNET_SDK_DIR}/lib/libRNUAPI.so"
    )
    # Allow linking on OpenSSL 3 dev hosts where libRNUAPI.so's libssl.so.1.1 is provided at runtime (e.g. compat-openssl11)
    # Use DT_RPATH (--disable-new-dtags) so transitive deps (libTerminalInfoAPI.so, libkcc.so, etc.) resolve from $ORIGIN/rootnet
    target_link_options(RootNetTradeGateway PRIVATE
        -Wl,--allow-shlib-undefined
        -Wl,--disable-new-dtags
    )
    set_target_properties(RootNetTradeGateway PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${QT_PLUG_DIR}"
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
        BUILD_RPATH "$ORIGIN:$ORIGIN/rootnet"
        INSTALL_RPATH "$ORIGIN:$ORIGIN/rootnet"
    )
    set(QT_ROOTNET_RUNTIME_DIR "${QT_PLUG_DIR}/rootnet")
    add_custom_command(TARGET RootNetTradeGateway POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${QT_ROOTNET_RUNTIME_DIR}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${ROOTNET_SDK_DIR}/lib/libRNUAPI.so"
            "${ROOTNET_SDK_DIR}/lib/libTerminalInfoAPI.so"
            "${ROOTNET_SDK_DIR}/lib/libkcc.so"
            "${ROOTNET_SDK_DIR}/lib/libHsFutuSystemInfo.so"
            "${ROOTNET_SDK_DIR}/lib/libLinuxDataCollect.so"
            "${ROOTNET_SDK_DIR}/lib/libcrypto.so.6"
            "${QT_ROOTNET_RUNTIME_DIR}/"
        COMMENT "Copying RootNet UAPI runtime shared libraries into ${QT_ROOTNET_RUNTIME_DIR}"
    )
endif()
