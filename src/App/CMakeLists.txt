add_executable(QuantTrader
    QuantApp.cpp
    QuantApp.h
    main.cpp
)

target_include_directories(QuantTrader PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(QuantTrader PRIVATE
    qt_strategy
    qt_engine
    qt_gateway
    qt_core
    qt_common
)

set_target_properties(QuantTrader PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${QT_BIN_DIR}"
    ENABLE_EXPORTS ON
)

add_custom_command(TARGET QuantTrader POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${QT_PLUG_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/config" "${QT_BIN_DIR}"
    COMMENT "Copying runtime configs into ${QT_BIN_DIR}"
)
