#pragma once

#include <string>
#include <string_view>

namespace ut::core {

std::wstring widen(std::string_view text);
std::string narrow(std::wstring_view text);
std::wstring lowercase(std::wstring_view text);
std::wstring trim(std::wstring_view text);
bool starts_with_ci(std::wstring_view value, std::wstring_view prefix);
bool contains_ci(std::wstring_view haystack, std::wstring_view needle);

} // namespace ut::core
