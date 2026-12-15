#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace ut::core {

std::wstring format_uint(std::uint64_t value);
/// Shortens a long path from the middle, keeping the start and the file name.
std::wstring shorten_path_middle(std::wstring_view path, std::size_t max_length);
std::wstring file_name_of(std::wstring_view path);
std::wstring strip_extension(std::wstring_view name);

} // namespace ut::core
