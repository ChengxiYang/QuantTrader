
#1. 确定CMake的最低版本需求
cmake_minimum_required(VERSION 3.16)

#2. 确定工程名
project(WTSUtils LANGUAGES C CXX)
SET(CMAKE_CXX_STANDARD 17)

SET(LIBRARY_OUTPUT_PATH ${CMAKE_BINARY_DIR}/build_${PLATFORM}/${CMAKE_BUILD_TYPE}/libs)

LIST(APPEND INCS "${CMAKE_CURRENT_SOURCE_DIR}/../ThirdParty/yamlcpp")

#3. 添加源码
file(GLOB SRCS "*.cpp" "../ThirdParty/zstdlib/*.c" "../ThirdParty/yamlcpp/*.cpp")
file(GLOB HDRS "*.h" "../ThirdParty/zstdlib/*.h")

LIST(APPEND SRCS "./StackTracer/StackTracer.cpp")

INCLUDE_DIRECTORIES(${INCS})

#4. 编译成动态库，并生成库文件
add_library(WTSUtils STATIC ${SRCS} ${HDRS})