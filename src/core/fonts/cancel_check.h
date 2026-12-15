#pragma once

#include <functional>

namespace ut::core {

/// Returns true when an in-flight font scan has been superseded or the app is shutting down.
using CancelCheck = std::function<bool()>;

} // namespace ut::core
