# MarketData modules: QtMarketData (real-time quote parser adapter)

# --- QtMarketData ---
add_library(QtMarketData STATIC
	ParserAdapter.cpp
	ParserAdapter.h
)
target_link_libraries(QtMarketData PUBLIC
	QtTools
	QtUtils
)
set_target_properties(QtMarketData PROPERTIES
	ARCHIVE_OUTPUT_DIRECTORY "${WT_LIB_DIR}"
)
