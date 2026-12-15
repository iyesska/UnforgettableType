#pragma once

#include <cstddef>
#include <initializer_list>
#include <string>
#include <string_view>

namespace ut::core {

enum class Language {
    System,
    English,
    Spanish,
};

void set_language(Language language);
Language language_setting();
Language effective_language();
/// BCP-47 tag of the interface language, used for localized font names.
const wchar_t* effective_locale();

/// Translates an English string into the effective interface language.
std::wstring tr(std::wstring_view english);
/// Translates and replaces every "{}" placeholder with the given arguments in order.
std::wstring tr(std::wstring_view english, std::initializer_list<std::wstring_view> args);
/// Chooses the singular or plural English key, translates it and fills "{}" with the count.
std::wstring count_text(std::size_t count, std::wstring_view english_one,
                        std::wstring_view english_many);

} // namespace ut::core
