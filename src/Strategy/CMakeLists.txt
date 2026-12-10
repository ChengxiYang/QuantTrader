add_library(qt_strategy STATIC
    CalendarSpreadArbi.cpp
    CalendarSpreadArbi.h
    IndexCashCarryArbi.cpp
    IndexCashCarryArbi.h
    ObiMarketMaker.cpp
    ObiMarketMaker.h
    StrategyFactory.cpp
    StrategyFactory.h
)

target_include_directories(qt_strategy PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(qt_strategy PUBLIC
    qt_engine
    qt_core
    qt_common
)
set_target_properties(qt_strategy PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${QT_LIB_DIR}"
)
