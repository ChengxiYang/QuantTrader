# Backtest targets (QtBtCore, QtBtPorter, QtBtRunner), mock plugins, and unit tests

# --- QtBtCore ---
file(GLOB WTBTCORE_SRCS CONFIGURE_DEPENDS backtest/QtBtCore/*.cpp)
file(GLOB WTBTCORE_HDRS CONFIGURE_DEPENDS backtest/QtBtCore/*.h)

add_library(QtBtCore STATIC ${WTBTCORE_SRCS} ${WTBTCORE_HDRS})
set_target_properties(QtBtCore PROPERTIES
	ARCHIVE_OUTPUT_DIRECTORY "${WT_LIB_DIR}"
)

# --- QtBtPorter ---
file(GLOB WTBTPORTER_SRCS CONFIGURE_DEPENDS backtest/QtBtPorter/*.cpp)
file(GLOB WTBTPORTER_HDRS CONFIGURE_DEPENDS backtest/QtBtPorter/*.h)

add_library(QtBtPorter SHARED ${WTBTPORTER_SRCS} ${WTBTPORTER_HDRS})
target_link_libraries(QtBtPorter PRIVATE
	QtBtCore
	QtTools
	QtUtils
	dl
	pthread
	Boost::filesystem
)
set_target_properties(QtBtPorter PROPERTIES
	LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}/QtBtPorter"
	CXX_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN 1
	LINK_FLAGS_RELEASE -s
)

# --- QtBtRunner ---
file(GLOB WTBTRUNNER_SRCS CONFIGURE_DEPENDS backtest/QtBtRunner/*.cpp)
file(GLOB WTBTRUNNER_HDRS CONFIGURE_DEPENDS backtest/QtBtRunner/*.h)

add_executable(QtBtRunner ${WTBTRUNNER_SRCS} ${WTBTRUNNER_HDRS})
target_link_libraries(QtBtRunner PRIVATE
	QtBtCore
	QtTools
	QtUtils
	Boost::filesystem
	pthread
	dl
)
set_target_properties(QtBtRunner PROPERTIES
	RUNTIME_OUTPUT_DIRECTORY "${WT_BIN_DIR}/QtBtRunner"
	LINK_FLAGS_RELEASE -s
)

# --- Mock plugins (tests/mock: ParserMock & TraderMock) ---
option(WT_BUILD_MOCKS "Build mock quote parser and mock trader plugins" ON)
if(WT_BUILD_MOCKS)
	file(MAKE_DIRECTORY
		"${WT_BIN_DIR}/QtRunner/parsers/"
		"${WT_BIN_DIR}/QtRunner/traders/"
		"${WT_BIN_DIR}/QtPorter/parsers/"
		"${WT_BIN_DIR}/QtPorter/traders/"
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
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:ParserMock>" "${WT_BIN_DIR}/QtPorter/parsers/"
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
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:TraderMock>" "${WT_BIN_DIR}/QtPorter/traders/"
		COMMENT "mock trader plugin staged"
	)
endif()

# --- Unit tests ---
if(BUILD_TESTING)
	set(WT_UNIT_OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/unit")
	file(MAKE_DIRECTORY "${WT_UNIT_OUT_DIR}")

	add_library(QtTestMsgQue SHARED unit/TestMsgQue.cpp)
	set_target_properties(QtTestMsgQue PROPERTIES
		OUTPUT_NAME QtMsgQue
		LIBRARY_OUTPUT_DIRECTORY "${WT_UNIT_OUT_DIR}"
	)

	add_executable(EventNotifierTest unit/EventNotifierTest.cpp)
	target_link_libraries(EventNotifierTest PRIVATE
		QtCore
		QtTools
		QtUtils
		QtTestMsgQue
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
		add_dependencies(XtpModuleTest TraderXTP QtRunner QtPorter)
		set_target_properties(XtpModuleTest PROPERTIES
			RUNTIME_OUTPUT_DIRECTORY "${WT_UNIT_OUT_DIR}"
		)

		add_test(NAME XTP.module COMMAND XtpModuleTest "$<TARGET_FILE_DIR:TraderXTP>")
		set_tests_properties(XTP.module PROPERTIES TIMEOUT 10)
		foreach(runtime QtRunner QtPorter)
			add_test(NAME XTP.${runtime} COMMAND XtpModuleTest "$<TARGET_FILE_DIR:${runtime}>/traders")
			set_tests_properties(XTP.${runtime} PROPERTIES TIMEOUT 10)
		endforeach()
	endif()
endif()
