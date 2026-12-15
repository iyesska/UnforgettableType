#pragma once

#include "core/fonts/font_types.h"

#include <string>
#include <string_view>

namespace ut::core {

std::wstring css_quote(std::wstring_view value);
std::wstring css_url_from_path(std::wstring_view path);
std::wstring css_font_format(std::wstring_view path);
std::wstring css_font_style(DWRITE_FONT_STYLE style);
std::wstring css_font_stretch(DWRITE_FONT_STRETCH stretch);
/// CSS @font-face rules for every face in the family plus the matching font stack.
/// Installed families and font collections emit only local() sources; loose single-face files
/// also get a percent-encoded file URL.
std::wstring build_font_css(const FontFamily& family);

} // namespace ut::core
