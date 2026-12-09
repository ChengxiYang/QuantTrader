#include "QtHftStraFact.h"
#include "QtStraObiMarketMaker.h"

#include <cstring>

const char* HFT_FACT_NAME = "QtHftStraFact";

extern "C" {
EXPORT_FLAG IHftStrategyFact* createStrategyFact() {
    IHftStrategyFact* fact = new WtHftStraFact();
    return fact;
}

EXPORT_FLAG void deleteStrategyFact(IHftStrategyFact*& fact) {
    if (fact != nullptr) {
        delete fact;
        fact = nullptr;
    }
}
}

WtHftStraFact::WtHftStraFact() {}

WtHftStraFact::~WtHftStraFact() {}

HftStrategy* WtHftStraFact::createStrategy(const char* name, const char* id) {
    if (name != nullptr && std::strcmp(name, "ObiMarketMaker") == 0) {
        return new QtStraObiMarketMaker(id);
    }
    return nullptr;
}

bool WtHftStraFact::deleteStrategy(HftStrategy* stra) {
    if (stra == nullptr) return true;

    if (std::strcmp(stra->getFactName(), HFT_FACT_NAME) != 0) return false;

    delete stra;
    return true;
}

void WtHftStraFact::enumStrategy(FuncEnumHftStrategyCallback cb) {
    if (cb != nullptr) {
        cb(HFT_FACT_NAME, "ObiMarketMaker", true);
    }
}

const char* WtHftStraFact::getName() { return HFT_FACT_NAME; }
