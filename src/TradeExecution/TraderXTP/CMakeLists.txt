
#1. 确定CMake的最低版本需求
cmake_minimum_required(VERSION 3.16)

#2. 确定工程名
PROJECT(TraderXTP LANGUAGES CXX)
SET(CMAKE_CXX_STANDARD 17)

SET(SRC  
	${PROJECT_SOURCE_DIR}/TraderXTP.cpp
	${PROJECT_SOURCE_DIR}/TraderXTP.h	
)

SET(LIBRARY_OUTPUT_PATH ${CMAKE_BINARY_DIR}/build_${PLATFORM}/${CMAKE_BUILD_TYPE}/bin)

INCLUDE_DIRECTORIES(${INCS})
LINK_DIRECTORIES(${LNKS})
ADD_LIBRARY(TraderXTP SHARED ${SRC})
target_include_directories(TraderXTP PRIVATE "${XTP_SDK_DIR}")

SET(LIBS
	${CMAKE_DL_LIBS}
	Threads::Threads
	Boost::thread
	Boost::filesystem
)
TARGET_LINK_LIBRARIES(TraderXTP ${LIBS})

SET_TARGET_PROPERTIES(TraderXTP PROPERTIES
	CXX_VISIBILITY_PRESET hidden
	C_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN 1
	LINK_FLAGS_RELEASE -s
	LINK_DEPENDS "${XTP_SDK_DIR}/libxtptraderapi.so")

add_custom_command(TARGET TraderXTP POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${XTP_SDK_DIR}/libxtptraderapi.so" "$<TARGET_FILE_DIR:TraderXTP>/"
	VERBATIM)

