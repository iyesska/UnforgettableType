#include "core/storage/settings.h"

#include "core/text/utf8.h"

#include <windows.h>
#include <knownfolders.h>
#include <shlobj.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace ut::core {
namespace {

std::wstring local_app_data_dir() {
    PWSTR path = nullptr;
    std::wstring result;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path)) &&
        path != nullptr) {
        result = path;
        CoTaskMemFree(path);
    }
    if (result.empty()) {
        wchar_t buffer[MAX_PATH] = {};
        const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
        if (length > 0 && length < MAX_PATH) {
            result = std::wstring(buffer, length);
        }
    }
    return result;
}

/// Quotes a free-form value so leading/trailing spaces, '=', quotes and line breaks survive a
/// round trip through the INI file.
std::wstring quote_value(std::wstring_view value) {
    std::wstring result = L"\"";
    for (const wchar_t character : value) {
        switch (character) {
        case L'\\':
            result += L"\\\\";
            break;
        case L'"':
            result += L"\\\"";
            break;
        case L'\n':
            result += L"\\n";
            break;
        case L'\r':
            result += L"\\r";
            break;
        case L'\t':
            result += L"\\t";
            break;
        default:
            result.push_back(character);
            break;
        }
    }
    result.push_back(L'"');
    return result;
}

/// Parses a quoted value produced by quote_value. Unquoted legacy values are returned trimmed.
std::wstring parse_text_value(std::wstring_view raw) {
    const std::wstring trimmed = trim(raw);
    if (trimmed.size() >= 2 && trimmed.front() == L'"' && trimmed.back() == L'"') {
        std::wstring result;
        bool valid = true;
        for (std::size_t index = 1; index + 1 < trimmed.size(); ++index) {
            const wchar_t character = trimmed[index];
            if (character == L'"') {
                valid = false;
                break;
            }
            if (character != L'\\') {
                result.push_back(character);
                continue;
            }
            if (index + 2 >= trimmed.size()) {
                valid = false;
                break;
            }
            const wchar_t escaped = trimmed[++index];
            switch (escaped) {
            case L'\\':
                result.push_back(L'\\');
                break;
            case L'"':
                result.push_back(L'"');
                break;
            case L'n':
                result.push_back(L'\n');
                break;
            case L'r':
                result.push_back(L'\r');
                break;
            case L't':
                result.push_back(L'\t');
                break;
            default:
                valid = false;
                break;
            }
            if (!valid) {
                break;
            }
        }
        if (valid) {
            return result;
        }
    }
    return trimmed;
}

std::wstring serialize(const Settings& settings) {
    std::wstring output;
    output += L"[app]\n";
    output += L"theme=" +
              std::wstring(settings.theme == ThemeMode::Dark
                               ? L"dark"
                               : (settings.theme == ThemeMode::Light ? L"light" : L"system")) +
              L"\n";
    output += L"language=" +
              std::wstring(settings.language == Language::English
                               ? L"english"
                               : (settings.language == Language::Spanish ? L"spanish" : L"system")) +
              L"\n";
    output += L"preview_text=" + quote_value(settings.preview_text) + L"\n";
    output += L"specimen_size=" + std::to_wstring(settings.specimen_size) + L"\n";
    output += L"maximized=" + std::wstring(settings.maximized ? L"1" : L"0") + L"\n";
    output += L"window_x=" + std::to_wstring(settings.window_x) + L"\n";
    output += L"window_y=" + std::to_wstring(settings.window_y) + L"\n";
    output += L"window_width=" + std::to_wstring(settings.window_width) + L"\n";
    output += L"window_height=" + std::to_wstring(settings.window_height) + L"\n";

    output += L"\n[loose]\n";
    for (const std::wstring& source : settings.loose_sources) {
        output += L"source=" + source + L"\n";
    }
    output += L"\n[favorites]\n";
    for (const std::wstring& favorite : settings.favorites) {
        output += L"key=" + favorite + L"\n";
    }
    return output;
}

} // namespace

std::wstring default_settings_path() {
    const std::wstring base = local_app_data_dir();
    if (base.empty()) {
        return {};
    }
    return base + L"\\UnforgettableType\\settings.ini";
}

Settings load_settings(const std::wstring& path) {
    Settings settings;
    if (path.empty()) {
        return settings;
    }
    std::ifstream file(std::filesystem::path(path), std::ios::binary);
    if (!file) {
        return settings;
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    std::string bytes = buffer.str();
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB &&
        static_cast<unsigned char>(bytes[2]) == 0xBF) {
        bytes.erase(0, 3);
    }
    const std::wstring text = widen(bytes);

    std::wstring section;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find(L'\n', start);
        if (end == std::wstring::npos) {
            end = text.size();
        }
        std::wstring raw_line = text.substr(start, end - start);
        start = end + 1;
        if (!raw_line.empty() && raw_line.back() == L'\r') {
            raw_line.pop_back();
        }
        const std::wstring line = trim(raw_line);

        if (line.empty() || line.front() == L'#' || line.front() == L';') {
            continue;
        }
        if (line.front() == L'[' && line.back() == L']') {
            section = lowercase(trim(std::wstring_view(line).substr(1, line.size() - 2)));
            continue;
        }
        const std::size_t equals = raw_line.find(L'=');
        if (equals == std::wstring::npos) {
            continue;
        }
        const std::wstring key = lowercase(trim(std::wstring_view(raw_line).substr(0, equals)));
        const std::wstring_view raw_value = std::wstring_view(raw_line).substr(equals + 1);
        const std::wstring value = trim(raw_value);

        if (section == L"app") {
            if (key == L"theme") {
                const std::wstring mode = lowercase(value);
                settings.theme = mode == L"dark"
                                     ? ThemeMode::Dark
                                     : (mode == L"light" ? ThemeMode::Light : ThemeMode::System);
            } else if (key == L"language") {
                const std::wstring mode = lowercase(value);
                if (mode == L"english") {
                    settings.language = Language::English;
                } else if (mode == L"spanish") {
                    settings.language = Language::Spanish;
                } else {
                    settings.language = Language::System;
                }
            } else if (key == L"preview_text") {
                const std::wstring parsed = parse_text_value(raw_value);
                if (!parsed.empty()) {
                    settings.preview_text = parsed;
                }
            } else if (key == L"specimen_size") {
                const int size = _wtoi(value.c_str());
                settings.specimen_size = size == 0
                                             ? kDefaultSpecimenSize
                                             : std::clamp(size, kMinSpecimenSize, kMaxSpecimenSize);
            } else if (key == L"maximized") {
                settings.maximized = value == L"1" || lowercase(value) == L"true";
            } else if (key == L"window_x") {
                settings.window_x = _wtoi(value.c_str());
            } else if (key == L"window_y") {
                settings.window_y = _wtoi(value.c_str());
            } else if (key == L"window_width") {
                settings.window_width = _wtoi(value.c_str());
            } else if (key == L"window_height") {
                settings.window_height = _wtoi(value.c_str());
            }
        } else if (section == L"loose") {
            if (key == L"source" && !value.empty()) {
                settings.loose_sources.push_back(value);
            }
        } else if (section == L"favorites") {
            if (key == L"key" && !value.empty()) {
                settings.favorites.push_back(value);
            }
        }
    }
    if (settings.window_width > 0 && settings.window_height > 0) {
        settings.has_window_position = true;
    }
    return settings;
}

bool save_settings(const std::wstring& path, const Settings& settings) {
    if (path.empty()) {
        return false;
    }
    const std::filesystem::path target(path);
    std::error_code error;
    if (!target.parent_path().empty()) {
        std::filesystem::create_directories(target.parent_path(), error);
    }
    // Write next to the target first, then swap it in one step. A crash or a full disk can
    // then never leave a half-written settings.ini behind.
    const std::wstring temporary = path + L".tmp";
    const std::string bytes = narrow(serialize(settings));
    {
        std::ofstream file(std::filesystem::path(temporary), std::ios::binary | std::ios::trunc);
        if (!file) {
            return false;
        }
        file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        file.flush();
        if (!file.good()) {
            file.close();
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            return false;
        }
    }
    if (MoveFileExW(temporary.c_str(), path.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == FALSE) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        return false;
    }
    return true;
}

} // namespace ut::core
