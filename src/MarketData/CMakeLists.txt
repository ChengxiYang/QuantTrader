# MarketData modules: WtDataStorage (read-only) and WtDtHelper

# --- WtDataStorage ---
file(GLOB WTDATASTORAGE_SRCS CONFIGURE_DEPENDS WtDataStorage/*.cpp)
file(GLOB WTDATASTORAGE_HDRS CONFIGURE_DEPENDS WtDataStorage/*.h)

add_library(WtDataStorage SHARED ${WTDATASTORAGE_SRCS} ${WTDATASTORAGE_HDRS})
target_link_libraries(WtDataStorage PRIVATE
	WTSUtils
	dl
	pthread
	Boost::filesystem
)
set_target_properties(WtDataStorage PROPERTIES
	LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}"
	CXX_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN 1
	LINK_FLAGS_RELEASE -s
)

# --- WtDtHelper ---
file(GLOB WTDTHELPER_SRCS CONFIGURE_DEPENDS WtDtHelper/*.cpp)
file(GLOB WTDTHELPER_HDRS CONFIGURE_DEPENDS WtDtHelper/*.h)

add_library(WtDtHelper SHARED ${WTDTHELPER_SRCS} ${WTDTHELPER_HDRS})
target_link_libraries(WtDtHelper PRIVATE
	WTSUtils
	WTSTools
	dl
	Boost::filesystem
)
set_target_properties(WtDtHelper PROPERTIES
	LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}/WtDtHelper"
	CXX_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN 1
	LINK_FLAGS_RELEASE -s
)
