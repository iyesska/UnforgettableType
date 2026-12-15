#pragma once

#include "core/fonts/cancel_check.h"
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
/// The returned library owns the DirectWrite collections the UI needs, so the UI thread never
/// enumerates fonts or builds collections itself. The optional check stops long scans early.
FontLibrary build_font_library(const ScanRequest& request, const CancelCheck& cancelled = {});

} // namespace ut::core
