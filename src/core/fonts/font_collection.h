#pragma once

#include "core/fonts/cancel_check.h"

#include <dwrite.h>
#include <dwrite_3.h>
#include <wrl/client.h>

#include <string>
#include <string_view>
#include <vector>

namespace ut::core {

/// Reads a localized string, trying the preferred locale, then the fallbacks, then index 0.
std::wstring localized_string(IDWriteLocalizedStrings* strings, std::wstring_view preferred,
                               std::wstring_view fallback, std::wstring_view second_fallback = {});
/// Resolves the on-disk path of a local font file, or an empty string when unavailable.
std::wstring font_file_path(IDWriteFontFile* file);
/// Builds a font collection from loose font files so they can be previewed without installing.
bool create_file_collection(IDWriteFactory* factory, const std::vector<std::wstring>& files,
                            Microsoft::WRL::ComPtr<IDWriteFontCollection>& out,
                            std::vector<std::wstring>* rejected = nullptr,
                            const CancelCheck& cancelled = {});

} // namespace ut::core
