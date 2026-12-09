# MarketData modules: QtDataStorage (read-only)

# --- QtDataStorage ---
file(GLOB WTDATASTORAGE_SRCS CONFIGURE_DEPENDS QtDataStorage/*.cpp)
file(GLOB WTDATASTORAGE_HDRS CONFIGURE_DEPENDS QtDataStorage/*.h)

add_library(QtDataStorage SHARED ${WTDATASTORAGE_SRCS} ${WTDATASTORAGE_HDRS})
target_link_libraries(QtDataStorage PRIVATE
	QtUtils
	dl
	pthread
)
set_target_properties(QtDataStorage PROPERTIES
	LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}"
	CXX_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN 1
	LINK_FLAGS_RELEASE -s
)
