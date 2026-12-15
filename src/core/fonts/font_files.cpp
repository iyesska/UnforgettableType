#include "core/fonts/font_files.h"

#include "core/text/utf8.h"

#include <windows.h>
#include <knownfolders.h>
#include <shlobj.h>

#include <algorithm>
#include <filesystem>
#include <system_error>

namespace ut::core {
namespace {

constexpr std::size_t kMaxScannedFiles = 4000;
constexpr int kMaxScanDepth = 8;

bool has_font_extension(std::wstring_view path) {
    const std::size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring_view::npos) {
        return false;
    }
    std::wstring extension = lowercase(path.substr(dot));
    return extension == L".ttf" || extension == L".otf" || extension == L".ttc" ||
           extension == L".otc";
}

void collect_directory(const std::filesystem::path& directory, int depth,
                       std::vector<std::wstring>& collected, const CancelCheck& cancelled) {
    if (depth > kMaxScanDepth || collected.size() >= kMaxScannedFiles) {
        return;
    }
    if (cancelled && cancelled()) {
        return;
    }
    std::error_code error;
    std::vector<std::filesystem::path> subdirectories;
    std::vector<std::filesystem::path> fonts;

    std::filesystem::directory_iterator iterator(directory, error);
    if (error) {
        return;
    }
    for (const auto& entry : iterator) {
        if (collected.size() + fonts.size() >= kMaxScannedFiles) {
            break;
        }
        if (cancelled && cancelled()) {
            return;
        }
        std::error_code status_error;
        const bool is_directory = entry.is_directory(status_error);
        if (status_error) {
            continue;
        }
        if (is_directory) {
            const std::wstring name = entry.path().filename().wstring();
            if (!name.empty() && name.front() != L'.') {
                subdirectories.push_back(entry.path());
            }
            continue;
        }
        if (entry.is_regular_file(status_error) && !status_error &&
            has_font_extension(entry.path().wstring())) {
            fonts.push_back(entry.path());
        }
    }

    std::sort(fonts.begin(), fonts.end(),
              [](const std::filesystem::path& left, const std::filesystem::path& right) {
                  return lowercase(left.wstring()) < lowercase(right.wstring());
              });
    for (const auto& font : fonts) {
        collected.push_back(canonical_path(font.wstring()));
    }
    std::sort(subdirectories.begin(), subdirectories.end());

    for (const auto& child : subdirectories) {
        if (collected.size() >= kMaxScannedFiles) {
            break;
        }
        if (cancelled && cancelled()) {
            return;
        }
        collect_directory(child, depth + 1, collected, cancelled);
    }
}

} // namespace

bool is_font_file_path(std::wstring_view path) {
    return has_font_extension(path);
}

std::wstring canonical_path(std::wstring_view path) {
    std::wstring input = trim(path);
    if (input.empty()) {
        return {};
    }
    const DWORD needed = GetFullPathNameW(input.c_str(), 0, nullptr, nullptr);
    if (needed == 0) {
        return input;
    }
    std::wstring result(static_cast<std::size_t>(needed), L'\0');
    const DWORD written = GetFullPathNameW(input.c_str(), needed, result.data(), nullptr);
    if (written == 0) {
        return input;
    }
    result.resize(written);
    std::replace(result.begin(), result.end(), L'/', L'\\');
    while (result.size() > 3 && result.back() == L'\\') {
        result.pop_back();
    }
    return result;
}

bool same_path(std::wstring_view left, std::wstring_view right) {
    const std::wstring a = canonical_path(left);
    const std::wstring b = canonical_path(right);
    if (a.empty() || b.empty()) {
        return false;
    }
    return CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b.c_str(),
                                static_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
}

std::wstring per_user_fonts_dir() {
    PWSTR local_app_data = nullptr;
    std::wstring result;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local_app_data)) &&
        local_app_data != nullptr) {
        result = local_app_data;
        result += L"\\Microsoft\\Windows\\Fonts";
    }
    if (local_app_data != nullptr) {
        CoTaskMemFree(local_app_data);
    }
    if (result.empty()) {
        wchar_t buffer[MAX_PATH] = {};
        const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
        if (length > 0 && length < MAX_PATH) {
            result = std::wstring(buffer, length) + L"\\Microsoft\\Windows\\Fonts";
        }
    }
    return canonical_path(result);
}

bool is_inside_directory(std::wstring_view path, std::wstring_view directory) {
    if (path.empty() || directory.empty()) {
        return false;
    }
    std::wstring file = canonical_path(path);
    std::wstring folder = canonical_path(directory);
    if (file.size() <= folder.size() + 1) {
        return false;
    }
    if (file[folder.size()] != L'\\') {
        return false;
    }
    return CompareStringOrdinal(file.c_str(), static_cast<int>(folder.size()), folder.c_str(),
                                static_cast<int>(folder.size()), TRUE) == CSTR_EQUAL;
}

bool is_user_font_path(std::wstring_view path) {
    return is_inside_directory(path, per_user_fonts_dir());
}

std::vector<std::wstring> expand_font_sources(const std::vector<std::wstring>& sources,
                                              const CancelCheck& cancelled) {
    std::vector<std::wstring> collected;
    for (const std::wstring& source : sources) {
        if (cancelled && cancelled()) {
            return {};
        }
        const std::wstring path = canonical_path(source);
        if (path.empty()) {
            continue;
        }
        const DWORD attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            continue;
        }
        if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            collect_directory(std::filesystem::path(path), 0, collected, cancelled);
        } else if (has_font_extension(path)) {
            collected.push_back(path);
        }
        if (collected.size() >= kMaxScannedFiles) {
            break;
        }
    }
    if (cancelled && cancelled()) {
        return {};
    }

    std::vector<std::wstring> unique;
    std::vector<std::wstring> seen;
    for (std::wstring& file : collected) {
        const std::wstring identity = lowercase(file);
        if (std::find(seen.begin(), seen.end(), identity) != seen.end()) {
            continue;
        }
        seen.push_back(identity);
        unique.push_back(std::move(file));
    }
    return unique;
}

} // namespace ut::core
