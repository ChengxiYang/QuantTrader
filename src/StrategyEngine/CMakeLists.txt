# StrategyEngine modules: WtCore, WtCtaStraFact, WtArbiStraFact, WtHftStraFact

# --- WtCore ---
file(GLOB WTCORE_SRCS CONFIGURE_DEPENDS
	WtCore/*.cpp
	cta/*.cpp
	hft/*.cpp
	arbi/*.cpp
)
file(GLOB WTCORE_HDRS CONFIGURE_DEPENDS
	WtCore/*.h
	cta/*.h
	hft/*.h
	arbi/*.h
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

# --- WtArbiStraFact (HFT-based Arbitrage Strategy Factory) ---
file(GLOB WTARBISTRAFACT_SRCS CONFIGURE_DEPENDS arbi/WtArbiStraFact/*.cpp)
file(GLOB WTARBISTRAFACT_HDRS CONFIGURE_DEPENDS arbi/WtArbiStraFact/*.h)

add_library(WtArbiStraFact SHARED ${WTARBISTRAFACT_SRCS} ${WTARBISTRAFACT_HDRS})
target_link_libraries(WtArbiStraFact PRIVATE
	dl
)
set_target_properties(WtArbiStraFact PROPERTIES
	LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}"
	CXX_VISIBILITY_PRESET hidden
	C_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN 1
	LINK_FLAGS_RELEASE -s
)

# --- WtHftStraFact (HFT Microstructure / Market-Making Strategy Factory) ---
file(GLOB WTHFTSTRAFACT_SRCS CONFIGURE_DEPENDS hft/WtHftStraFact/*.cpp)
file(GLOB WTHFTSTRAFACT_HDRS CONFIGURE_DEPENDS hft/WtHftStraFact/*.h)

add_library(WtHftStraFact SHARED ${WTHFTSTRAFACT_SRCS} ${WTHFTSTRAFACT_HDRS})
target_link_libraries(WtHftStraFact PRIVATE
	dl
)
set_target_properties(WtHftStraFact PROPERTIES
	LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}"
	CXX_VISIBILITY_PRESET hidden
	C_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN 1
	LINK_FLAGS_RELEASE -s
)

