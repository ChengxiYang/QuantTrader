#pragma once

#include <cstdint>
#include <map>
#include <vector>

#include "QtDataDef.hpp"
#include "QtMarcos.h"
#include "QtTradeDef.hpp"

NS_QT_BEGIN

typedef std::vector<uint32_t> OrderIDs;
typedef std::map<uint32_t, WTSOrderInfo> OrderMap;

NS_QT_END
