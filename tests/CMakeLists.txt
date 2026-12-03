# Backtest targets (WtBtCore, WtBtPorter, WtBtRunner), mock plugins, and unit tests

# --- WtBtCore ---
file(GLOB WTBTCORE_SRCS CONFIGURE_DEPENDS backtest/WtBtCore/*.cpp)
file(GLOB WTBTCORE_HDRS CONFIGURE_DEPENDS backtest/WtBtCore/*.h)

add_library(WtBtCore STATIC ${WTBTCORE_SRCS} ${WTBTCORE_HDRS})
set_target_properties(WtBtCore PROPERTIES
	ARCHIVE_OUTPUT_DIRECTORY "${WT_LIB_DIR}"
)

# --- WtBtPorter ---
file(GLOB WTBTPORTER_SRCS CONFIGURE_DEPENDS backtest/WtBtPorter/*.cpp)
file(GLOB WTBTPORTER_HDRS CONFIGURE_DEPENDS backtest/WtBtPorter/*.h)

add_library(WtBtPorter SHARED ${WTBTPORTER_SRCS} ${WTBTPORTER_HDRS})
target_link_libraries(WtBtPorter PRIVATE
	WtBtCore
	WTSTools
	WTSUtils
	dl
	pthread
	Boost::filesystem
)
set_target_properties(WtBtPorter PROPERTIES
	LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}/WtBtPorter"
	CXX_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN 1
	LINK_FLAGS_RELEASE -s
)

# --- WtBtRunner ---
file(GLOB WTBTRUNNER_SRCS CONFIGURE_DEPENDS backtest/WtBtRunner/*.cpp)
file(GLOB WTBTRUNNER_HDRS CONFIGURE_DEPENDS backtest/WtBtRunner/*.h)

add_executable(WtBtRunner ${WTBTRUNNER_SRCS} ${WTBTRUNNER_HDRS})
target_link_libraries(WtBtRunner PRIVATE
	WtBtCore
	WTSTools
	WTSUtils
	Boost::filesystem
	pthread
	dl
)
set_target_properties(WtBtRunner PROPERTIES
	RUNTIME_OUTPUT_DIRECTORY "${WT_BIN_DIR}/WtBtRunner"
	LINK_FLAGS_RELEASE -s
)

# --- Mock plugins (tests/mock: ParserMock & TraderMock) ---
option(WT_BUILD_MOCKS "Build mock quote parser and mock trader plugins" ON)
if(WT_BUILD_MOCKS)
	file(MAKE_DIRECTORY
		"${WT_BIN_DIR}/QtRunner/parsers/"
		"${WT_BIN_DIR}/QtRunner/traders/"
		"${WT_BIN_DIR}/WtPorter/parsers/"
		"${WT_BIN_DIR}/WtPorter/traders/"
	)

	add_library(ParserMock SHARED
		mock/ParserMock/ParserMock.cpp
		mock/ParserMock/ParserMock.h
	)
	target_link_libraries(ParserMock PRIVATE
		Threads::Threads
	)
	set_target_properties(ParserMock PROPERTIES
		LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}"
		CXX_VISIBILITY_PRESET hidden
		C_VISIBILITY_PRESET hidden
		VISIBILITY_INLINES_HIDDEN 1
		LINK_FLAGS_RELEASE -s
	)
	add_custom_command(TARGET ParserMock POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:ParserMock>" "${WT_BIN_DIR}/QtRunner/parsers/"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:ParserMock>" "${WT_BIN_DIR}/WtPorter/parsers/"
		COMMENT "mock parser plugin staged"
	)

	add_library(TraderMock SHARED
		mock/TraderMock/TraderMock.cpp
		mock/TraderMock/TraderMock.h
	)
	target_link_libraries(TraderMock PRIVATE
		Threads::Threads
	)
	set_target_properties(TraderMock PROPERTIES
		LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}"
		CXX_VISIBILITY_PRESET hidden
		C_VISIBILITY_PRESET hidden
		VISIBILITY_INLINES_HIDDEN 1
		LINK_FLAGS_RELEASE -s
	)
	add_custom_command(TARGET TraderMock POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:TraderMock>" "${WT_BIN_DIR}/QtRunner/traders/"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:TraderMock>" "${WT_BIN_DIR}/WtPorter/traders/"
		COMMENT "mock trader plugin staged"
	)
endif()

# --- Unit tests ---
if(BUILD_TESTING)
	set(WT_UNIT_OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/unit")
	file(MAKE_DIRECTORY "${WT_UNIT_OUT_DIR}")

	add_library(WtTestMsgQue SHARED unit/TestMsgQue.cpp)
	set_target_properties(WtTestMsgQue PROPERTIES
		OUTPUT_NAME WtMsgQue
		LIBRARY_OUTPUT_DIRECTORY "${WT_UNIT_OUT_DIR}"
	)

	add_executable(EventNotifierTest unit/EventNotifierTest.cpp)
	target_link_libraries(EventNotifierTest PRIVATE
		WtCore
		WTSTools
		WTSUtils
		WtTestMsgQue
		Boost::filesystem
		Boost::thread
		pthread
		${CMAKE_DL_LIBS}
	)
	set_target_properties(EventNotifierTest PROPERTIES
		RUNTIME_OUTPUT_DIRECTORY "${WT_UNIT_OUT_DIR}"
	)

	foreach(scenario uninitialized idle drain)
		add_test(NAME EventNotifier.${scenario} COMMAND EventNotifierTest ${scenario})
		set_tests_properties(EventNotifier.${scenario} PROPERTIES
			WORKING_DIRECTORY "${WT_UNIT_OUT_DIR}"
			TIMEOUT 10
		)
	endforeach()

	if(TARGET TraderXTP)
		add_executable(XtpModuleTest unit/XtpModuleTest.cpp)
		target_link_libraries(XtpModuleTest PRIVATE ${CMAKE_DL_LIBS})
		add_dependencies(XtpModuleTest TraderXTP QtRunner WtPorter)
		set_target_properties(XtpModuleTest PROPERTIES
			RUNTIME_OUTPUT_DIRECTORY "${WT_UNIT_OUT_DIR}"
		)

		add_test(NAME XTP.module COMMAND XtpModuleTest "$<TARGET_FILE_DIR:TraderXTP>")
		set_tests_properties(XTP.module PROPERTIES TIMEOUT 10)
		foreach(runtime QtRunner WtPorter)
			add_test(NAME XTP.${runtime} COMMAND XtpModuleTest "$<TARGET_FILE_DIR:${runtime}>/traders")
			set_tests_properties(XTP.${runtime} PROPERTIES TIMEOUT 10)
		endforeach()
	endif()
endif()
