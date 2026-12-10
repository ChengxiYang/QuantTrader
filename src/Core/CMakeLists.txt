add_library(qt_core STATIC
    Config.h
    ConfigLoader.cpp
    Instrument.h
    InstrumentRegistry.cpp
    MarketData.h
    Order.h
    Types.h
)

target_include_directories(qt_core PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(qt_core PUBLIC
    qt_common
    ${QT_YAML_TARGET}
)
set_target_properties(qt_core PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${QT_LIB_DIR}"
)
