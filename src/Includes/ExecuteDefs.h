#pragma once

#include <cstdint>
#include <vector>

#include "QtCollection.hpp"
#include "QtDataDef.hpp"
#include "QtMarcos.h"

NS_QT_BEGIN

typedef std::vector<uint32_t> OrderIDs;
typedef WTSMap<uint32_t> OrderMap;

NS_QT_END