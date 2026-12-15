#pragma once

#include <windows.h>

#include <string>

namespace ut::platform {

/// Formats a Win32 error code as the system message followed by the numeric code.
std::wstring format_win32_error(DWORD error_code);

} // namespace ut::platform
