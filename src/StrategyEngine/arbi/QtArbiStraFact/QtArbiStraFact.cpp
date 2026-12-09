#include "QtArbiStraFact.h"
#include "QtStraCalendarArbi.h"
#include "QtStraIndexArbi.h"

#include <cstring>

const char* FACT_NAME = "QtArbiStraFact";

extern "C" {
EXPORT_FLAG IHftStrategyFact* createStrategyFact() {
    IHftStrategyFact* fact = new WtArbiStraFact();
    return fact;
}

EXPORT_FLAG void deleteStrategyFact(IHftStrategyFact*& fact) {
    if (fact != nullptr) {
        delete fact;
        fact = nullptr;
    }
}
}

WtArbiStraFact::WtArbiStraFact() {}

WtArbiStraFact::~WtArbiStraFact() {}

HftStrategy* WtArbiStraFact::createStrategy(const char* name, const char* id) {
    if (name == nullptr) return nullptr;

    if (std::strcmp(name, "IndexCashCarryArbi") == 0) {
        return new QtStraIndexArbi(id);
    }
    if (std::strcmp(name, "CalendarSpreadArbi") == 0) {
        return new QtStraCalendarArbi(id);
    }
    return nullptr;
}

bool WtArbiStraFact::deleteStrategy(HftStrategy* stra) {
    if (stra == nullptr) return true;

    if (std::strcmp(stra->getFactName(), FACT_NAME) != 0) return false;

    delete stra;
    return true;
}

void WtArbiStraFact::enumStrategy(FuncEnumHftStrategyCallback cb) {
    if (cb != nullptr) {
        cb(FACT_NAME, "IndexCashCarryArbi", false);
        cb(FACT_NAME, "CalendarSpreadArbi", true);
    }
}

const char* WtArbiStraFact::getName() { return FACT_NAME; }
