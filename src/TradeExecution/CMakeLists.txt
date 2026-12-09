# TradeExecution modules: TraderXTP, WtExeFact, WtPorter, QtRunner

# --- TraderXTP (optional live XTP adapter) ---
if(WT_BUILD_XTP)
	add_library(TraderXTP SHARED
		TraderXTP/TraderXTP.cpp
		TraderXTP/TraderXTP.h
	)
	target_include_directories(TraderXTP PRIVATE "${XTP_SDK_DIR}")
	target_link_libraries(TraderXTP PRIVATE
		${CMAKE_DL_LIBS}
		Threads::Threads
		Boost::thread
		Boost::filesystem
	)
	set_target_properties(TraderXTP PROPERTIES
		LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}"
		CXX_VISIBILITY_PRESET hidden
		C_VISIBILITY_PRESET hidden
		VISIBILITY_INLINES_HIDDEN 1
		LINK_FLAGS_RELEASE -s
		LINK_DEPENDS "${XTP_SDK_DIR}/libxtptraderapi.so"
	)
	add_custom_command(TARGET TraderXTP POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			"${XTP_SDK_DIR}/libxtptraderapi.so" "$<TARGET_FILE_DIR:TraderXTP>/"
		VERBATIM
	)
endif()

# --- WtExeFact ---
file(GLOB WTEXEFACT_SRCS CONFIGURE_DEPENDS WtExeFact/*.cpp)
file(GLOB WTEXEFACT_HDRS CONFIGURE_DEPENDS WtExeFact/*.h)

add_library(WtExeFact SHARED ${WTEXEFACT_SRCS} ${WTEXEFACT_HDRS})
set_target_properties(WtExeFact PROPERTIES
	LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}"
	CXX_VISIBILITY_PRESET hidden
	C_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN 1
	LINK_FLAGS_RELEASE -s
)

# --- WtPorter ---
set(WTPORTER_OUT_DIR "${WT_BIN_DIR}/WtPorter")
file(GLOB WTPORTER_SRCS CONFIGURE_DEPENDS WtPorter/*.cpp)
file(GLOB WTPORTER_HDRS CONFIGURE_DEPENDS WtPorter/*.h)

add_library(WtPorter SHARED ${WTPORTER_SRCS} ${WTPORTER_HDRS})
target_link_libraries(WtPorter PRIVATE
	WtCore
	WTSTools
	WTSUtils
	dl
	pthread
	Boost::filesystem
	Boost::thread
)
add_dependencies(WtPorter WtExeFact WtDataStorage WtCtaStraFact WtArbiStraFact WtHftStraFact)
set_target_properties(WtPorter PROPERTIES
	LIBRARY_OUTPUT_DIRECTORY "${WTPORTER_OUT_DIR}"
	CXX_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN 1
	LINK_FLAGS_RELEASE -s
)

file(MAKE_DIRECTORY
	"${WTPORTER_OUT_DIR}/parsers/"
	"${WTPORTER_OUT_DIR}/traders/"
	"${WTPORTER_OUT_DIR}/executer/"
	"${WTPORTER_OUT_DIR}/cta/"
	"${WTPORTER_OUT_DIR}/hft/"
)
add_custom_command(TARGET WtPorter POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:WtExeFact>" "${WTPORTER_OUT_DIR}/executer/"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:WtDataStorage>" "${WTPORTER_OUT_DIR}/"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:WtCtaStraFact>" "${WTPORTER_OUT_DIR}/cta/"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:WtArbiStraFact>" "${WTPORTER_OUT_DIR}/hft/"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:WtHftStraFact>" "${WTPORTER_OUT_DIR}/hft/"
	COMMENT "depends modules copied"
)
if(TARGET TraderXTP)
	add_dependencies(WtPorter TraderXTP)
	set_property(TARGET WtPorter APPEND PROPERTY LINK_DEPENDS
		"$<TARGET_FILE:TraderXTP>" "${XTP_SDK_DIR}/libxtptraderapi.so"
	)
	add_custom_command(TARGET WtPorter POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:TraderXTP>" "${WTPORTER_OUT_DIR}/traders/"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "${XTP_SDK_DIR}/libxtptraderapi.so" "${WTPORTER_OUT_DIR}/traders/"
		COMMENT "copy XTP trader module and SDK"
		VERBATIM
	)
endif()

# --- QtRunner ---
set(QTRUNNER_OUT_DIR "${WT_BIN_DIR}/QtRunner")
file(GLOB QTRUNNER_SRCS CONFIGURE_DEPENDS QtRunner/*.cpp)
file(GLOB QTRUNNER_HDRS CONFIGURE_DEPENDS QtRunner/*.h)

add_executable(QtRunner "${CMAKE_SOURCE_DIR}/src/main.cpp" ${QTRUNNER_SRCS} ${QTRUNNER_HDRS})
target_link_libraries(QtRunner PRIVATE
	WtCore
	WTSTools
	WTSUtils
	dl
	pthread
	Boost::filesystem
	Boost::thread
)
add_dependencies(QtRunner WtExeFact WtDataStorage WtCtaStraFact WtArbiStraFact WtHftStraFact)
set_target_properties(QtRunner PROPERTIES
	RUNTIME_OUTPUT_DIRECTORY "${QTRUNNER_OUT_DIR}"
	LINK_FLAGS_RELEASE -s
)

file(MAKE_DIRECTORY
	"${QTRUNNER_OUT_DIR}/parsers/"
	"${QTRUNNER_OUT_DIR}/traders/"
	"${QTRUNNER_OUT_DIR}/executer/"
	"${QTRUNNER_OUT_DIR}/cta/"
	"${QTRUNNER_OUT_DIR}/hft/"
)
add_custom_command(TARGET QtRunner POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:WtExeFact>" "${QTRUNNER_OUT_DIR}/executer/"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:WtDataStorage>" "${QTRUNNER_OUT_DIR}/"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:WtCtaStraFact>" "${QTRUNNER_OUT_DIR}/cta/"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:WtArbiStraFact>" "${QTRUNNER_OUT_DIR}/hft/"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:WtHftStraFact>" "${QTRUNNER_OUT_DIR}/hft/"
	COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/config" "${QTRUNNER_OUT_DIR}"
	COMMENT "depends modules and runtime configs copied"
)
if(TARGET TraderXTP)
	add_dependencies(QtRunner TraderXTP)
	set_property(TARGET QtRunner APPEND PROPERTY LINK_DEPENDS
		"$<TARGET_FILE:TraderXTP>" "${XTP_SDK_DIR}/libxtptraderapi.so"
	)
	add_custom_command(TARGET QtRunner POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:TraderXTP>" "${QTRUNNER_OUT_DIR}/traders/"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different "${XTP_SDK_DIR}/libxtptraderapi.so" "${QTRUNNER_OUT_DIR}/traders/"
		COMMENT "copy XTP trader module and SDK"
		VERBATIM
	)
endif()
