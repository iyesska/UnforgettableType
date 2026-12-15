#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace ut::core {

/// True for files DirectWrite can load from disk: TTF, OTF, TTC and OTC.
bool is_font_file_path(std::wstring_view path);
std::wstring canonical_path(std::wstring_view path);
bool same_path(std::wstring_view left, std::wstring_view right);
std::wstring per_user_fonts_dir();
bool is_inside_directory(std::wstring_view path, std::wstring_view directory);
bool is_user_font_path(std::wstring_view path);

/// Expands files and folders into a sorted, de-duplicated list of font files.
std::vector<std::wstring> expand_font_sources(const std::vector<std::wstring>& sources);

} // namespace ut::core
