# Common libraries: WTSUtils (SysUtils + ThirdParty) and WTSTools (Tools)

# --- WTSUtils ---
file(GLOB WTSUTILS_SRCS CONFIGURE_DEPENDS
	SysUtils/*.cpp
	SysUtils/StackTracer/StackTracer.cpp
	ThirdParty/zstdlib/*.c
	ThirdParty/yamlcpp/*.cpp
)
file(GLOB WTSUTILS_HDRS CONFIGURE_DEPENDS
	SysUtils/*.h
	ThirdParty/zstdlib/*.h
)

add_library(WTSUtils STATIC ${WTSUTILS_SRCS} ${WTSUTILS_HDRS})
target_include_directories(WTSUtils PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/yamlcpp")
set_target_properties(WTSUtils PROPERTIES
	ARCHIVE_OUTPUT_DIRECTORY "${WT_LIB_DIR}"
)

# --- WTSTools ---
file(GLOB WTSTOOLS_SRCS CONFIGURE_DEPENDS Tools/*.cpp)
file(GLOB WTSTOOLS_HDRS CONFIGURE_DEPENDS Tools/*.h)

add_library(WTSTools STATIC ${WTSTOOLS_SRCS} ${WTSTOOLS_HDRS})
set_target_properties(WTSTools PROPERTIES
	ARCHIVE_OUTPUT_DIRECTORY "${WT_LIB_DIR}"
)
