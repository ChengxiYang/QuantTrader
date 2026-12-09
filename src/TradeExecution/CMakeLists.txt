# TradeExecution modules: QtTradeExecution, TraderXTP, QtRunner

# --- QtTradeExecution (TraderAdapter + ActionPolicyMgr + ITrdNotifySink) ---
add_library(QtTradeExecution STATIC
	TraderAdapter.cpp
	TraderAdapter.h
	ActionPolicyMgr.cpp
	ActionPolicyMgr.h
	ITrdNotifySink.h
)
target_link_libraries(QtTradeExecution PUBLIC
	QtTools
	QtUtils
)
set_target_properties(QtTradeExecution PROPERTIES
	ARCHIVE_OUTPUT_DIRECTORY "${WT_LIB_DIR}"
)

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

# --- QtRunner ---
set(QTRUNNER_OUT_DIR "${WT_BIN_DIR}/QtRunner")
file(GLOB QTRUNNER_SRCS CONFIGURE_DEPENDS QtRunner/*.cpp)
file(GLOB QTRUNNER_HDRS CONFIGURE_DEPENDS QtRunner/*.h)

add_executable(QtRunner "${CMAKE_SOURCE_DIR}/src/main.cpp" ${QTRUNNER_SRCS} ${QTRUNNER_HDRS})
target_link_libraries(QtRunner PRIVATE
	QtCore
	QtTools
	QtUtils
	dl
	pthread
)
add_dependencies(QtRunner QtArbiStraFact QtHftStraFact)
set_target_properties(QtRunner PROPERTIES
	RUNTIME_OUTPUT_DIRECTORY "${QTRUNNER_OUT_DIR}"
	LINK_FLAGS_RELEASE -s
)

file(MAKE_DIRECTORY
	"${QTRUNNER_OUT_DIR}/parsers/"
	"${QTRUNNER_OUT_DIR}/traders/"
	"${QTRUNNER_OUT_DIR}/hft/"
)
add_custom_command(TARGET QtRunner POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:QtArbiStraFact>" "${QTRUNNER_OUT_DIR}/hft/"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:QtHftStraFact>" "${QTRUNNER_OUT_DIR}/hft/"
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
