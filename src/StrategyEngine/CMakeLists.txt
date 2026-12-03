# StrategyEngine modules: WtCore, WtCtaStraFact, WtSelStraFact

# --- WtCore ---
file(GLOB WTCORE_SRCS CONFIGURE_DEPENDS
	WtCore/*.cpp
	cta/*.cpp
	hft/*.cpp
	sel/*.cpp
)
file(GLOB WTCORE_HDRS CONFIGURE_DEPENDS
	WtCore/*.h
	cta/*.h
	hft/*.h
	sel/*.h
)

add_library(WtCore STATIC ${WTCORE_SRCS} ${WTCORE_HDRS})
set_target_properties(WtCore PROPERTIES
	ARCHIVE_OUTPUT_DIRECTORY "${WT_LIB_DIR}"
)

# --- WtCtaStraFact ---
file(GLOB WTCTASTRAFACT_SRCS CONFIGURE_DEPENDS cta/WtCtaStraFact/*.cpp)
file(GLOB WTCTASTRAFACT_HDRS CONFIGURE_DEPENDS cta/WtCtaStraFact/*.h)

add_library(WtCtaStraFact SHARED ${WTCTASTRAFACT_SRCS} ${WTCTASTRAFACT_HDRS})
target_link_libraries(WtCtaStraFact PRIVATE
	Boost::filesystem
	dl
)
set_target_properties(WtCtaStraFact PROPERTIES
	LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}"
	CXX_VISIBILITY_PRESET hidden
	C_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN 1
	LINK_FLAGS_RELEASE -s
)

# --- WtSelStraFact ---
file(GLOB WTSELSTRAFACT_SRCS CONFIGURE_DEPENDS sel/WtSelStraFact/*.cpp)
file(GLOB WTSELSTRAFACT_HDRS CONFIGURE_DEPENDS sel/WtSelStraFact/*.h)

add_library(WtSelStraFact SHARED ${WTSELSTRAFACT_SRCS} ${WTSELSTRAFACT_HDRS})
target_link_libraries(WtSelStraFact PRIVATE
	Boost::filesystem
	dl
)
set_target_properties(WtSelStraFact PROPERTIES
	LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}"
	CXX_VISIBILITY_PRESET hidden
	C_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN 1
	LINK_FLAGS_RELEASE -s
)
