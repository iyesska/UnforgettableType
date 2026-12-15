#pragma once

#include "core/text/localization.h"

#include <string>
#include <vector>

namespace ut::core {

enum class ThemeMode {
    System,
    Dark,
    Light,
};

inline constexpr wchar_t kDefaultPreviewText[] =
    L"The quick brown fox jumps over the lazy dog";
inline constexpr int kDefaultSpecimenSize = 48;
inline constexpr int kMinSpecimenSize = 20;
inline constexpr int kMaxSpecimenSize = 120;

struct Settings {
    ThemeMode theme = ThemeMode::System;
    Language language = Language::System;
    std::wstring preview_text = kDefaultPreviewText;
    int specimen_size = 48;

    bool has_window_position = false;
    int window_x = 0;
    int window_y = 0;
    int window_width = 0;
    int window_height = 0;
    bool maximized = false;

    /// Font files and folders the user added to the library.
    std::vector<std::wstring> loose_sources;
    /// Stable family keys marked as favorites.
    std::vector<std::wstring> favorites;
};

std::wstring default_settings_path();
Settings load_settings(const std::wstring& path);
bool save_settings(const std::wstring& path, const Settings& settings);

} // namespace ut::core
