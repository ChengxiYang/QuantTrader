# StrategyEngine modules: QtCore, QtCtaStraFact, QtArbiStraFact, QtHftStraFact

# --- QtCore ---
file(GLOB WTCORE_SRCS CONFIGURE_DEPENDS
	QtCore/*.cpp
	cta/*.cpp
	hft/*.cpp
	arbi/*.cpp
)
file(GLOB WTCORE_HDRS CONFIGURE_DEPENDS
	QtCore/*.h
	cta/*.h
	hft/*.h
	arbi/*.h
)

add_library(QtCore STATIC ${WTCORE_SRCS} ${WTCORE_HDRS})
set_target_properties(QtCore PROPERTIES
	ARCHIVE_OUTPUT_DIRECTORY "${WT_LIB_DIR}"
)

# --- QtCtaStraFact ---
file(GLOB WTCTASTRAFACT_SRCS CONFIGURE_DEPENDS cta/QtCtaStraFact/*.cpp)
file(GLOB WTCTASTRAFACT_HDRS CONFIGURE_DEPENDS cta/QtCtaStraFact/*.h)

add_library(QtCtaStraFact SHARED ${WTCTASTRAFACT_SRCS} ${WTCTASTRAFACT_HDRS})
target_link_libraries(QtCtaStraFact PRIVATE
	Boost::filesystem
	dl
)
set_target_properties(QtCtaStraFact PROPERTIES
	LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}"
	CXX_VISIBILITY_PRESET hidden
	C_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN 1
	LINK_FLAGS_RELEASE -s
)

# --- QtArbiStraFact (HFT-based Arbitrage Strategy Factory) ---
file(GLOB WTARBISTRAFACT_SRCS CONFIGURE_DEPENDS arbi/QtArbiStraFact/*.cpp)
file(GLOB WTARBISTRAFACT_HDRS CONFIGURE_DEPENDS arbi/QtArbiStraFact/*.h)

add_library(QtArbiStraFact SHARED ${WTARBISTRAFACT_SRCS} ${WTARBISTRAFACT_HDRS})
target_link_libraries(QtArbiStraFact PRIVATE
	dl
)
set_target_properties(QtArbiStraFact PROPERTIES
	LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}"
	CXX_VISIBILITY_PRESET hidden
	C_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN 1
	LINK_FLAGS_RELEASE -s
)

# --- QtHftStraFact (HFT Microstructure / Market-Making Strategy Factory) ---
file(GLOB WTHFTSTRAFACT_SRCS CONFIGURE_DEPENDS hft/QtHftStraFact/*.cpp)
file(GLOB WTHFTSTRAFACT_HDRS CONFIGURE_DEPENDS hft/QtHftStraFact/*.h)

add_library(QtHftStraFact SHARED ${WTHFTSTRAFACT_SRCS} ${WTHFTSTRAFACT_HDRS})
target_link_libraries(QtHftStraFact PRIVATE
	dl
)
set_target_properties(QtHftStraFact PROPERTIES
	LIBRARY_OUTPUT_DIRECTORY "${WT_BIN_DIR}"
	CXX_VISIBILITY_PRESET hidden
	C_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN 1
	LINK_FLAGS_RELEASE -s
)

