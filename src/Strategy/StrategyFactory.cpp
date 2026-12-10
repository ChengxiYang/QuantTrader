#include "Strategy/StrategyFactory.h"

#include "Strategy/CalendarSpreadArbi.h"
#include "Strategy/IndexCashCarryArbi.h"
#include "Strategy/ObiMarketMaker.h"

namespace qt {

std::unique_ptr<IStrategy> create_builtin_strategy(std::string_view type_name) {
    if (type_name == "ObiMarketMaker") {
        return std::make_unique<ObiMarketMaker>();
    }
    if (type_name == "IndexCashCarryArbi") {
        return std::make_unique<IndexCashCarryArbi>();
    }
    if (type_name == "CalendarSpreadArbi") {
        return std::make_unique<CalendarSpreadArbi>();
    }
    return nullptr;
}

}  // namespace qt
