# Common libraries: QtUtils (SysUtils) and QtTools (Tools)

# --- QtUtils ---
file(GLOB QTUTILS_SRCS CONFIGURE_DEPENDS
	SysUtils/*.cpp
	SysUtils/StackTracer/StackTracer.cpp
)
file(GLOB QTUTILS_HDRS CONFIGURE_DEPENDS
	SysUtils/*.h
)

add_library(QtUtils STATIC ${QTUTILS_SRCS} ${QTUTILS_HDRS})
target_link_libraries(QtUtils PUBLIC
	${QT_YAML_CPP_TARGET}
	${ZSTD_LIBRARY}
)
set_target_properties(QtUtils PROPERTIES
	ARCHIVE_OUTPUT_DIRECTORY "${WT_LIB_DIR}"
)

# --- QtTools ---
file(GLOB QTTOOLS_SRCS CONFIGURE_DEPENDS Tools/*.cpp)
file(GLOB QTTOOLS_HDRS CONFIGURE_DEPENDS Tools/*.h)

add_library(QtTools STATIC ${QTTOOLS_SRCS} ${QTTOOLS_HDRS})
set_target_properties(QtTools PROPERTIES
	ARCHIVE_OUTPUT_DIRECTORY "${WT_LIB_DIR}"
)
