#pragma once

#include "core/fonts/font_types.h"

#include <string>
#include <vector>

namespace ut::core {

inline constexpr wchar_t kFontsRegistrySubkey[] =
    L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Fonts";

/// Where an install or uninstall reads and writes. An empty member falls back to the current
/// user's fonts folder or the real HKCU font registry key. Tests pass scratch locations here.
struct FontInstallScope {
    std::wstring fonts_dir;
    std::wstring registry_subkey;
};

/// Registry value name Windows expects for a per-user font: "Full Name (TrueType)".
std::wstring font_registry_value_name(const FontVariant& variant, const FontFamily& family);
/// Unique, canonical source files used by the family's variants.
std::vector<std::wstring> unique_family_files(const FontFamily& family);

/// Copies the family's files to the current user's fonts folder, registers them under HKCU
/// and announces the change. Never touches machine-wide fonts or other users' profiles.
bool install_family_for_user(const FontFamily& family, std::wstring& error);
bool install_family_for_user(const FontFamily& family, const FontInstallScope& scope,
                             std::wstring& error);
/// Removes a family installed for the current user. Refuses for system fonts or any file
/// outside the per-user fonts folder.
bool uninstall_family_for_user(const FontFamily& family, std::wstring& error);
bool uninstall_family_for_user(const FontFamily& family, const FontInstallScope& scope,
                               std::wstring& error);

} // namespace ut::core
