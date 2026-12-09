#pragma once

#include "QtMarcos.h"
#include "QtTypes.h"

NS_QT_BEGIN
class ILogHandler {
   public:
    virtual void handleLogAppend(QTLogLevel ll, const char* msg) = 0;
};
NS_QT_END