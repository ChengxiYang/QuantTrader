add_library(qt_common STATIC
    AsyncLogger.cpp
    AsyncLogger.h
    Clock.h
    CpuAffinity.h
    FixedString.h
    LatencyHistogram.h
    Macros.h
    SPSCQueue.h
    SignalHandler.cpp
    SignalHandler.h
)

target_include_directories(qt_common PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(qt_common PUBLIC
    fmt::fmt
    Threads::Threads
    ${CMAKE_DL_LIBS}
)
set_target_properties(qt_common PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${QT_LIB_DIR}"
)
