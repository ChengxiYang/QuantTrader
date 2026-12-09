#pragma once

#include <stdint.h>

#include "Includes/QtMarcos.h"

NS_QT_BEGIN
class WTSTradeInfo;
class WTSOrderInfo;

class IEventNotifier {
   public:
    virtual ~IEventNotifier() = default;

    virtual void notify(const char* trader, uint32_t localid, const char* stdCode, WTSTradeInfo* trdInfo) = 0;
    virtual void notify(const char* trader, uint32_t localid, const char* stdCode, WTSOrderInfo* ordInfo) = 0;
    virtual void notify(const char* trader, const char* message) = 0;
};

NS_QT_END
