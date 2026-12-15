#include "core/fonts/font_install.h"

#include "core/fonts/font_files.h"
#include "core/text/format.h"
#include "core/text/localization.h"
#include "core/text/utf8.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <set>
#include <system_error>
#include <utility>

namespace ut::core {
namespace {

void broadcast_font_change() {
    DWORD_PTR result = 0;
    SendMessageTimeoutW(HWND_BROADCAST, WM_FONTCHANGE, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 1500,
                        &result);
}

std::wstring registry_error(DWORD code) {
    return tr(L"Windows could not update the font registry ({}).",
              { std::to_wstring(code) });
}

bool files_equal(const std::wstring& left, const std::wstring& right) {
    WIN32_FILE_ATTRIBUTE_DATA left_info{};
    WIN32_FILE_ATTRIBUTE_DATA right_info{};
    if (GetFileAttributesExW(left.c_str(), GetFileExInfoStandard, &left_info) == FALSE ||
        GetFileAttributesExW(right.c_str(), GetFileExInfoStandard, &right_info) == FALSE) {
        return false;
    }
    if (left_info.nFileSizeHigh != right_info.nFileSizeHigh ||
        left_info.nFileSizeLow != right_info.nFileSizeLow) {
        return false;
    }
    HANDLE a = CreateFileW(left.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (a == INVALID_HANDLE_VALUE) {
        return false;
    }
    HANDLE b = CreateFileW(right.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (b == INVALID_HANDLE_VALUE) {
        CloseHandle(a);
        return false;
    }
    bool equal = true;
    std::vector<unsigned char> buffer_a(65536);
    std::vector<unsigned char> buffer_b(65536);
    for (;;) {
        DWORD read_a = 0;
        DWORD read_b = 0;
        if (ReadFile(a, buffer_a.data(), static_cast<DWORD>(buffer_a.size()), &read_a, nullptr) ==
                FALSE ||
            ReadFile(b, buffer_b.data(), static_cast<DWORD>(buffer_b.size()), &read_b, nullptr) ==
                FALSE) {
            equal = false;
            break;
        }
        if (read_a != read_b || std::memcmp(buffer_a.data(), buffer_b.data(), read_a) != 0) {
            equal = false;
            break;
        }
        if (read_a == 0) {
            break;
        }
    }
    CloseHandle(a);
    CloseHandle(b);
    return equal;
}

/// Picks a destination file name in the fonts folder. Reuses an identical file that is already
/// there and never overwrites a different one.
std::wstring choose_destination(const std::wstring& fonts_dir, const std::wstring& source,
                                bool& reused) {
    reused = false;
    const std::wstring name = file_name_of(source);
    const std::size_t dot = name.find_last_of(L'.');
    const std::wstring stem = dot == std::wstring::npos ? name : name.substr(0, dot);
    const std::wstring extension = dot == std::wstring::npos ? std::wstring() : name.substr(dot);

    for (int suffix = 1; suffix < 1000; ++suffix) {
        const std::wstring candidate_name =
            suffix == 1 ? name : stem + L"-" + format_uint(static_cast<std::uint64_t>(suffix)) + extension;
        const std::wstring candidate = fonts_dir + L"\\" + candidate_name;
        if (GetFileAttributesW(candidate.c_str()) == INVALID_FILE_ATTRIBUTES) {
            return candidate;
        }
        if (files_equal(source, candidate)) {
            reused = true;
            return candidate;
        }
    }
    return {};
}

/// True when the registry value exists, whatever its type. When it is a string, data receives
/// its contents without the terminating null.
bool registry_value_exists(HKEY key, const std::wstring& name, std::wstring& data) {
    data.clear();
    DWORD type = 0;
    DWORD size = 0;
    const LSTATUS status = RegQueryValueExW(key, name.c_str(), nullptr, &type, nullptr, &size);
    if (status == ERROR_FILE_NOT_FOUND) {
        return false;
    }
    if (status != ERROR_SUCCESS) {
        // Unreadable value: treat as occupied so the caller never overwrites it.
        data.clear();
        return true;
    }
    if ((type != REG_SZ && type != REG_EXPAND_SZ) || size == 0 || size > 32768) {
        data.clear();
        return true;
    }
    std::wstring buffer(static_cast<std::size_t>(size) / sizeof(wchar_t), L'\0');
    DWORD read_size = size;
    if (RegQueryValueExW(key, name.c_str(), nullptr, &type,
                         reinterpret_cast<BYTE*>(buffer.data()), &read_size) != ERROR_SUCCESS) {
        return true;
    }
    while (!buffer.empty() && buffer.back() == L'\0') {
        buffer.pop_back();
    }
    data = std::move(buffer);
    return true;
}

bool registry_data_matches_file(const std::wstring& data, const std::wstring& file) {
    const std::wstring trimmed = trim(data);
    if (trimmed.empty()) {
        return false;
    }
    // Machine fonts store a bare file name; per-user fonts usually store the full path. Accept
    // both so a value written either way is still recognized as this file.
    if (trimmed.find_first_of(L"\\/:") == std::wstring::npos) {
        const std::wstring name = file_name_of(file);
        return CompareStringOrdinal(trimmed.c_str(), static_cast<int>(trimmed.size()),
                                    name.c_str(), static_cast<int>(name.size()),
                                    TRUE) == CSTR_EQUAL;
    }
    return same_path(trimmed, file);
}

std::wstring resolve_fonts_dir(const FontInstallScope& scope) {
    return scope.fonts_dir.empty() ? per_user_fonts_dir() : canonical_path(scope.fonts_dir);
}

std::wstring resolve_registry_subkey(const FontInstallScope& scope) {
    return scope.registry_subkey.empty() ? std::wstring(kFontsRegistrySubkey) : scope.registry_subkey;
}

} // namespace

std::wstring font_registry_value_name(const FontVariant& variant, const FontFamily& family) {
    std::wstring base = trim(variant.full_name);
    if (base.empty()) {
        const std::wstring face = trim(variant.face_name);
        base = face.empty() || lowercase(face) == L"regular" ? family.name : family.name + L" " + face;
    }
    const std::wstring extension = [&] {
        const std::size_t dot = variant.file_path.find_last_of(L'.');
        return dot == std::wstring::npos ? std::wstring() : lowercase(variant.file_path.substr(dot));
    }();
    const std::wstring suffix =
        (extension == L".otf" || extension == L".otc") ? L" (OpenType)" : L" (TrueType)";
    constexpr std::size_t kMaxBaseLength = 255 - 12;
    if (base.size() > kMaxBaseLength) {
        base.resize(kMaxBaseLength);
    }
    return base + suffix;
}

std::vector<std::wstring> unique_family_files(const FontFamily& family) {
    std::vector<std::wstring> files;
    std::set<std::wstring> seen;
    for (const FontVariant& variant : family.variants) {
        if (variant.file_path.empty()) {
            continue;
        }
        const std::wstring path = canonical_path(variant.file_path);
        const std::wstring identity = lowercase(path);
        if (seen.insert(identity).second) {
            files.push_back(path);
        }
    }
    return files;
}

bool install_family_for_user(const FontFamily& family, std::wstring& error) {
    return install_family_for_user(family, FontInstallScope{}, error);
}

bool install_family_for_user(const FontFamily& family, const FontInstallScope& scope,
                             std::wstring& error) {
    error.clear();
    if (family.source != FontSource::File) {
        error = tr(L"This font is already installed.");
        return false;
    }
    const std::vector<std::wstring> source_files = unique_family_files(family);
    if (source_files.empty()) {
        error = tr(L"The font file could not be read.");
        return false;
    }

    const std::wstring fonts_dir = resolve_fonts_dir(scope);
    const std::wstring subkey = resolve_registry_subkey(scope);
    std::error_code directory_error;
    std::filesystem::create_directories(std::filesystem::path(fonts_dir), directory_error);
    if (directory_error) {
        error = tr(L"The user fonts folder could not be created ({}).",
                   { std::to_wstring(directory_error.value()) });
        return false;
    }

    HKEY key = nullptr;
    const LSTATUS open_status = RegCreateKeyExW(HKEY_CURRENT_USER, subkey.c_str(), 0,
                                                nullptr, 0, KEY_SET_VALUE | KEY_QUERY_VALUE,
                                                nullptr, &key, nullptr);
    if (open_status != ERROR_SUCCESS || key == nullptr) {
        error = registry_error(static_cast<DWORD>(open_status));
        return false;
    }

    std::vector<std::wstring> created_files;   // files this call copied
    std::vector<std::wstring> touched_files;   // every destination, for AddFontResource
    std::vector<std::wstring> loaded_files;    // destinations loaded by this call, for rollback
    std::vector<std::wstring> written_values;  // registry values created by this call
    std::set<std::wstring> claimed_values;     // lowercase value names used in this call
    std::set<std::wstring> registered_files;   // destinations already registered before this call
    bool success = false;

    // Rollback only undoes what this call changed: values that already existed (and files or
    // resources that belonged to an earlier install) are left exactly as they were.
    const auto rollback = [&] {
        for (const std::wstring& value : written_values) {
            RegDeleteValueW(key, value.c_str());
        }
        for (const std::wstring& file : loaded_files) {
            RemoveFontResourceExW(file.c_str(), 0, nullptr);
        }
        for (const std::wstring& file : created_files) {
            DeleteFileW(file.c_str());
        }
    };

    do {
        for (const FontVariant& variant : family.variants) {
            if (variant.file_path.empty()) {
                continue;
            }
            const std::wstring source = canonical_path(variant.file_path);
            bool reused = false;
            const std::wstring destination = choose_destination(fonts_dir, source, reused);
            if (destination.empty()) {
                error = tr(L"The font could not be saved.");
                break;
            }
            if (!reused) {
                if (CopyFileW(source.c_str(), destination.c_str(), TRUE) == FALSE) {
                    error = tr(L"The font could not be saved.") + L" " +
                            std::to_wstring(GetLastError());
                    break;
                }
                created_files.push_back(destination);
            }
            if (std::find(touched_files.begin(), touched_files.end(), destination) ==
                touched_files.end()) {
                touched_files.push_back(destination);
            }

            FontVariant normalized = variant;
            normalized.file_path = destination;
            const std::wstring base_name = font_registry_value_name(normalized, family);
            std::wstring value_name;
            bool already_registered = false;
            bool found_name = false;
            for (int suffix = 1; suffix < 1000; ++suffix) {
                const std::wstring candidate =
                    suffix == 1 ? base_name
                                : base_name + L" " + format_uint(static_cast<std::uint64_t>(suffix));
                if (claimed_values.count(lowercase(candidate)) != 0) {
                    continue;
                }
                std::wstring existing;
                if (!registry_value_exists(key, candidate, existing)) {
                    value_name = candidate;
                    found_name = true;
                    break;
                }
                if (same_path(existing, destination)) {
                    value_name = candidate;
                    already_registered = true;
                    found_name = true;
                    break;
                }
                // Occupied by a different font: never overwrite someone else's registration.
            }
            if (!found_name) {
                error = tr(L"The font could not be saved.");
                break;
            }
            claimed_values.insert(lowercase(value_name));
            if (already_registered) {
                registered_files.insert(lowercase(destination));
                continue;
            }

            const DWORD bytes = static_cast<DWORD>((destination.size() + 1) * sizeof(wchar_t));
            const LSTATUS set_status =
                RegSetValueExW(key, value_name.c_str(), 0, REG_SZ,
                               reinterpret_cast<const BYTE*>(destination.c_str()), bytes);
            if (set_status != ERROR_SUCCESS) {
                error = registry_error(static_cast<DWORD>(set_status));
                break;
            }
            written_values.push_back(value_name);
        }
        if (!error.empty()) {
            break;
        }
        for (const std::wstring& file : touched_files) {
            // Already registered by an earlier install: AddFontResourceEx would only bump the
            // session load count, which a later single uninstall would not fully release.
            if (registered_files.count(lowercase(file)) != 0) {
                continue;
            }
            if (AddFontResourceExW(file.c_str(), 0, nullptr) == 0) {
                error = tr(L"The font could not be loaded by Windows.");
                break;
            }
            loaded_files.push_back(file);
        }
        if (!error.empty()) {
            break;
        }
        success = true;
    } while (false);

    if (!success) {
        rollback();
    } else {
        broadcast_font_change();
    }
    RegCloseKey(key);
    return success;
}

bool uninstall_family_for_user(const FontFamily& family, std::wstring& error) {
    return uninstall_family_for_user(family, FontInstallScope{}, error);
}

bool uninstall_family_for_user(const FontFamily& family, const FontInstallScope& scope,
                               std::wstring& error) {
    error.clear();
    if (!family.per_user) {
        error = tr(L"Only fonts installed for your account can be removed from this app.");
        return false;
    }
    const std::vector<std::wstring> files = unique_family_files(family);
    if (files.empty()) {
        error = tr(L"The font could not be removed.");
        return false;
    }
    const std::wstring fonts_dir = resolve_fonts_dir(scope);
    const std::wstring subkey = resolve_registry_subkey(scope);
    for (const std::wstring& file : files) {
        if (!is_inside_directory(file, fonts_dir)) {
            error = tr(L"Only fonts installed for your account can be removed from this app.");
            return false;
        }
    }

    HKEY key = nullptr;
    std::vector<std::wstring> registry_values;
    const LSTATUS open_status = RegOpenKeyExW(HKEY_CURRENT_USER, subkey.c_str(), 0,
                                              KEY_QUERY_VALUE | KEY_SET_VALUE, &key);
    if (open_status != ERROR_SUCCESS && open_status != ERROR_FILE_NOT_FOUND) {
        error = registry_error(static_cast<DWORD>(open_status));
        return false;
    }
    if (open_status == ERROR_SUCCESS && key != nullptr) {
        for (DWORD index = 0;; ++index) {
            wchar_t name[512] = {};
            DWORD name_length = static_cast<DWORD>(std::size(name));
            DWORD type = 0;
            DWORD data_size = 0;
            LSTATUS status = RegEnumValueW(key, index, name, &name_length, nullptr, &type, nullptr,
                                           &data_size);
            if (status == ERROR_NO_MORE_ITEMS) {
                break;
            }
            if (status == ERROR_MORE_DATA || status != ERROR_SUCCESS) {
                continue;
            }
            if (type != REG_SZ && type != REG_EXPAND_SZ) {
                continue;
            }
            if (data_size == 0 || data_size > 32768) {
                continue;
            }
            std::wstring data(data_size / sizeof(wchar_t), L'\0');
            DWORD read_size = data_size;
            if (RegQueryValueExW(key, name, nullptr, &type,
                                 reinterpret_cast<BYTE*>(data.data()), &read_size) != ERROR_SUCCESS) {
                continue;
            }
            while (!data.empty() && data.back() == L'\0') {
                data.pop_back();
            }
            if (std::any_of(files.begin(), files.end(),
                            [&](const std::wstring& file) {
                                return registry_data_matches_file(data, file);
                            })) {
                registry_values.emplace_back(name);
            }
        }
    }

    // Unload the session font resources while the registry still lists them. If the
    // registry value is deleted first, Windows reloads the per-user font table and
    // RemoveFontResourceEx can no longer unload the face, which leaves it visible to
    // DirectWrite and GDI until the next font change or sign-in.
    for (const std::wstring& file : files) {
        RemoveFontResourceExW(file.c_str(), 0, nullptr);
    }

    bool registry_failed = false;
    DWORD registry_failure_code = 0;
    if (key != nullptr) {
        for (const std::wstring& value : registry_values) {
            const LSTATUS status = RegDeleteValueW(key, value.c_str());
            if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND && !registry_failed) {
                registry_failed = true;
                registry_failure_code = static_cast<DWORD>(status);
            }
        }
        RegCloseKey(key);
    }

    std::wstring failures;
    for (const std::wstring& file : files) {
        if (DeleteFileW(file.c_str()) == FALSE) {
            const DWORD code = GetLastError();
            if (code != ERROR_FILE_NOT_FOUND) {
                if (!failures.empty()) {
                    failures += L", ";
                }
                failures += file_name_of(file) + L" (" + std::to_wstring(code) + L")";
            }
        }
    }
    broadcast_font_change();
    if (registry_failed || !failures.empty()) {
        error.clear();
        if (registry_failed) {
            error = registry_error(registry_failure_code);
        }
        if (!failures.empty()) {
            if (!error.empty()) {
                error += L" ";
            }
            error += tr(L"Some font files could not be deleted: {}", { failures });
        }
        return false;
    }
    return true;
}

} // namespace ut::core
