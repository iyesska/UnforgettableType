#pragma once

#include <dwrite.h>
#include <wrl/client.h>

#include <string>
#include <vector>

namespace ut::core {

enum class FontSource {
    System,
    File,
};

struct FontAxis {
    std::wstring tag;
    std::wstring name;
    float min_value = 0.0f;
    float default_value = 0.0f;
    float max_value = 0.0f;
};

struct FontVariant {
    std::wstring face_name;
    std::wstring full_name;
    std::wstring postscript_name;
    DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_REGULAR;
    DWRITE_FONT_STYLE style = DWRITE_FONT_STYLE_NORMAL;
    DWRITE_FONT_STRETCH stretch = DWRITE_FONT_STRETCH_NORMAL;
    std::wstring file_path;
    unsigned int face_index = 0;
    bool simulated = false;
    bool variable = false;
    std::vector<FontAxis> axes;
};

struct FontFamily {
    std::wstring name;
    FontSource source = FontSource::System;
    std::vector<FontVariant> variants;

    std::wstring foundry;
    std::wstring designer;
    std::wstring version;
    std::wstring license;
    std::wstring license_url;
    std::wstring copyright;
    std::wstring trademark;

    /// True when the family is installed in the current user's fonts folder and can be
    /// uninstalled without administrator rights.
    bool per_user = false;
};

struct FontLibrary {
    std::vector<FontFamily> families;
    std::vector<std::wstring> loaded_files;
    std::vector<std::wstring> rejected_files;
    /// Collections built on the scan worker so the UI thread only adopts them.
    Microsoft::WRL::ComPtr<IDWriteFontCollection> system_collection;
    Microsoft::WRL::ComPtr<IDWriteFontCollection> loose_collection;
};

/// Stable identity for favorites and selection that survives rescans.
std::wstring family_key(const FontFamily& family);

} // namespace ut::core
