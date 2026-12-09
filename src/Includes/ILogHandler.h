#pragma once

#include "QtMarcos.h"
#include "QtTypes.h"

NS_WTP_BEGIN
class ILogHandler {
   public:
    virtual void handleLogAppend(QTLogLevel ll, const char* msg) = 0;
};
NS_WTP_END