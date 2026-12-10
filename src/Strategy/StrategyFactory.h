#pragma once

#include <memory>
#include <string_view>

#include "Engine/IStrategy.h"

namespace qt {

// Built-in static strategy factory (zero dynamic .so overhead for strategies).
std::unique_ptr<IStrategy> create_builtin_strategy(std::string_view type_name);

}  // namespace qt
