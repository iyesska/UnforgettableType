#pragma once

#include "core/fonts/font_types.h"
#include "core/text/localization.h"

#include <string>
#include <vector>

namespace ut::core {

struct ScanRequest {
    /// Font files or folders added by the user. Scanned for loose font files.
    std::vector<std::wstring> loose_sources;
    Language language = Language::English;
};

/// Enumerates installed fonts and loose font files. Safe to call from a worker thread.
FontLibrary build_font_library(const ScanRequest& request);

} // namespace ut::core
