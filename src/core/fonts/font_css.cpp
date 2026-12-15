#include "core/fonts/font_css.h"

#include "core/text/format.h"
#include "core/text/localization.h"
#include "core/text/utf8.h"

#include <windows.h>

#include <algorithm>

namespace ut::core {
namespace {

bool is_unreserved(unsigned char value) {
    return (value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z') ||
           (value >= '0' && value <= '9') || value == '-' || value == '.' || value == '_' ||
           value == '~' || value == '/' || value == ':';
}

std::wstring percent_encode_utf8(std::wstring_view text) {
    const std::string bytes = narrow(text);
    std::wstring result;
    static constexpr wchar_t kHex[] = L"0123456789ABCDEF";
    for (const char raw : bytes) {
        const auto value = static_cast<unsigned char>(raw);
        if (is_unreserved(value)) {
            result.push_back(static_cast<wchar_t>(value));
        } else {
            result.push_back(L'%');
            result.push_back(kHex[(value >> 4U) & 0x0FU]);
            result.push_back(kHex[value & 0x0FU]);
        }
    }
    return result;
}

std::wstring strip_suffix(std::wstring_view value) {
    std::wstring result = trim(value);
    while (!result.empty() && (result.back() == L'.' || result.back() == L',')) {
        result.pop_back();
    }
    return result;
}

std::wstring local_reference(const FontVariant& variant, const FontFamily& family) {
    if (!variant.postscript_name.empty()) {
        return variant.postscript_name;
    }
    if (!variant.full_name.empty()) {
        return variant.full_name;
    }
    if (!variant.face_name.empty()) {
        return family.name + L" " + variant.face_name;
    }
    return family.name;
}

} // namespace

std::wstring css_quote(std::wstring_view value) {
    std::wstring result = L"\"";
    for (const wchar_t character : value) {
        if (character == L'\\' || character == L'"') {
            result.push_back(L'\\');
        }
        result.push_back(character);
    }
    result.push_back(L'"');
    return result;
}

std::wstring css_url_from_path(std::wstring_view path) {
    std::wstring normalized = trim(path);
    std::replace(normalized.begin(), normalized.end(), L'\\', L'/');
    while (!normalized.empty() && normalized.front() == L'/') {
        normalized.erase(normalized.begin());
    }
    return L"file:///" + percent_encode_utf8(normalized);
}

std::wstring css_font_format(std::wstring_view path) {
    const std::size_t dot = path.find_last_of(L'.');
    const std::wstring extension =
        dot == std::wstring_view::npos ? std::wstring() : lowercase(path.substr(dot));
    if (extension == L".otf" || extension == L".otc") {
        return L"opentype";
    }
    return L"truetype";
}

std::wstring css_font_style(DWRITE_FONT_STYLE style) {
    switch (style) {
    case DWRITE_FONT_STYLE_ITALIC:
        return L"italic";
    case DWRITE_FONT_STYLE_OBLIQUE:
        return L"oblique";
    case DWRITE_FONT_STYLE_NORMAL:
    default:
        return L"normal";
    }
}

std::wstring build_font_css(const FontFamily& family) {
    std::wstring css;
    css += L"/* " + family.name + L" \u00B7 " +
           count_text(family.variants.size(), L"{} style", L"{} styles") + L" */\n";

    for (const FontVariant& variant : family.variants) {
        css += L"@font-face {\n";
        css += L"  font-family: " + css_quote(family.name) + L";\n";
        css += L"  src: local(" + css_quote(local_reference(variant, family)) + L")";
        if (!variant.file_path.empty()) {
            css += L", url(" + css_quote(css_url_from_path(variant.file_path)) + L") format(" +
                   css_quote(css_font_format(variant.file_path)) + L")";
        }
        css += L";\n";
        const auto weight = static_cast<int>(variant.weight);
        css += L"  font-weight: " + format_uint(static_cast<std::uint64_t>(std::clamp(weight, 1, 1000))) + L";\n";
        css += L"  font-style: " + css_font_style(variant.style) + L";\n";
        if (!variant.postscript_name.empty()) {
            css += L"  /* " + strip_suffix(variant.full_name.empty() ? variant.postscript_name
                                                                  : variant.full_name) + L" */\n";
        }
        css += L"  font-display: swap;\n";
        css += L"}\n\n";
    }

    css += L".specimen {\n";
    css += L"  font-family: " + css_quote(family.name) + L", sans-serif;\n";
    css += L"}\n";
    return css;
}

} // namespace ut::core
