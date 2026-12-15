#include "core/fonts/font_library.h"

#include "core/fonts/font_collection.h"
#include "core/fonts/font_files.h"
#include "core/text/format.h"
#include "core/text/utf8.h"

#include <windows.h>

#include <algorithm>
#include <set>
#include <utility>

using Microsoft::WRL::ComPtr;

namespace ut::core {
namespace {

std::wstring user_locale_name() {
    wchar_t buffer[LOCALE_NAME_MAX_LENGTH] = {};
    if (GetUserDefaultLocaleName(buffer, LOCALE_NAME_MAX_LENGTH) > 0) {
        return buffer;
    }
    return L"en-us";
}

std::wstring informational_string(IDWriteFont* font, DWRITE_INFORMATIONAL_STRING_ID id,
                                  std::wstring_view locale, std::wstring_view ui_locale) {
    if (font == nullptr) {
        return {};
    }
    ComPtr<IDWriteLocalizedStrings> strings;
    BOOL exists = FALSE;
    if (FAILED(font->GetInformationalStrings(id, &strings, &exists)) || exists == FALSE ||
        !strings) {
        return {};
    }
    return localized_string(strings.Get(), locale, ui_locale, L"en-us");
}

std::wstring axis_tag_text(DWRITE_FONT_AXIS_TAG tag) {
    const auto value = static_cast<std::uint32_t>(tag);
    std::wstring text;
    text.push_back(static_cast<wchar_t>((value >> 24U) & 0xFFU));
    text.push_back(static_cast<wchar_t>((value >> 16U) & 0xFFU));
    text.push_back(static_cast<wchar_t>((value >> 8U) & 0xFFU));
    text.push_back(static_cast<wchar_t>(value & 0xFFU));
    return text;
}

std::wstring axis_fallback_name(const std::wstring& tag) {
    if (tag == L"wght") {
        return tr(L"Weight");
    }
    if (tag == L"wdth") {
        return tr(L"Width");
    }
    if (tag == L"slnt") {
        return tr(L"Slant");
    }
    if (tag == L"opsz") {
        return tr(L"Optical size");
    }
    if (tag == L"ital") {
        return tr(L"Italic");
    }
    return tr(L"Custom axis") + L" (" + tag + L")";
}

void read_axes(IDWriteFontFace* face, std::wstring_view locale, std::wstring_view ui_locale,
               FontVariant& variant) {
    if (face == nullptr) {
        return;
    }
    ComPtr<IDWriteFontFace5> face5;
    if (FAILED(face->QueryInterface(IID_PPV_ARGS(&face5))) || !face5) {
        return;
    }
    if (face5->HasVariations() == FALSE) {
        return;
    }
    ComPtr<IDWriteFontResource> resource;
    if (FAILED(face5->GetFontResource(&resource)) || !resource) {
        return;
    }
    const UINT32 count = resource->GetFontAxisCount();
    if (count == 0) {
        return;
    }
    std::vector<DWRITE_FONT_AXIS_RANGE> ranges(count);
    if (FAILED(resource->GetFontAxisRanges(ranges.data(), count))) {
        return;
    }
    std::vector<DWRITE_FONT_AXIS_VALUE> defaults(count);
    if (FAILED(resource->GetDefaultFontAxisValues(defaults.data(), count))) {
        defaults.assign(count, DWRITE_FONT_AXIS_VALUE{});
    }

    bool any_variable = false;
    for (UINT32 index = 0; index < count; ++index) {
        const DWRITE_FONT_AXIS_RANGE& range = ranges[index];
        if (range.maxValue <= range.minValue) {
            continue;
        }
        any_variable = true;
        FontAxis axis;
        axis.tag = axis_tag_text(range.axisTag);
        axis.min_value = range.minValue;
        axis.max_value = range.maxValue;
        axis.default_value = defaults[index].value;
        ComPtr<IDWriteLocalizedStrings> names;
        if (SUCCEEDED(resource->GetAxisNames(index, &names)) && names) {
            axis.name = localized_string(names.Get(), locale, ui_locale, L"en-us");
        }
        if (axis.name.empty()) {
            axis.name = axis_fallback_name(axis.tag);
        }
        variant.axes.push_back(std::move(axis));
    }
    variant.variable = any_variable;
}

std::wstring variant_path(IDWriteFont* font, unsigned int& face_index) {
    face_index = 0;
    if (font == nullptr) {
        return {};
    }
    ComPtr<IDWriteFontFace> face;
    if (FAILED(font->CreateFontFace(&face)) || !face) {
        return {};
    }
    ComPtr<IDWriteFontFace3> face3;
    if (FAILED(face.As(&face3)) || !face3) {
        return {};
    }
    ComPtr<IDWriteFontFaceReference> reference;
    if (FAILED(face3->GetFontFaceReference(&reference)) || !reference) {
        return {};
    }
    face_index = reference->GetFontFaceIndex();
    ComPtr<IDWriteFontFile> file;
    if (FAILED(reference->GetFontFile(&file)) || !file) {
        return {};
    }
    return font_file_path(file.Get());
}

void fill_metadata(IDWriteFont* font, std::wstring_view locale, std::wstring_view ui_locale,
                   FontFamily& family) {
    if (family.foundry.empty()) {
        family.foundry = informational_string(font, DWRITE_INFORMATIONAL_STRING_MANUFACTURER,
                                              locale, ui_locale);
    }
    if (family.designer.empty()) {
        family.designer = informational_string(font, DWRITE_INFORMATIONAL_STRING_DESIGNER, locale,
                                               ui_locale);
    }
    if (family.version.empty()) {
        family.version = informational_string(font, DWRITE_INFORMATIONAL_STRING_VERSION_STRINGS,
                                              locale, ui_locale);
    }
    if (family.license.empty()) {
        family.license = informational_string(font, DWRITE_INFORMATIONAL_STRING_LICENSE_DESCRIPTION,
                                              locale, ui_locale);
    }
    if (family.license_url.empty()) {
        family.license_url = informational_string(font, DWRITE_INFORMATIONAL_STRING_LICENSE_INFO_URL,
                                                  locale, ui_locale);
    }
    if (family.copyright.empty()) {
        family.copyright = informational_string(font, DWRITE_INFORMATIONAL_STRING_COPYRIGHT_NOTICE,
                                                locale, ui_locale);
    }
    if (family.trademark.empty()) {
        family.trademark = informational_string(font, DWRITE_INFORMATIONAL_STRING_TRADEMARK, locale,
                                                ui_locale);
    }
}

void enumerate_collection(IDWriteFontCollection* collection, FontSource source,
                          std::wstring_view locale, std::wstring_view ui_locale,
                          FontLibrary& library, const CancelCheck& cancelled) {
    if (collection == nullptr) {
        return;
    }
    const UINT32 family_count = collection->GetFontFamilyCount();
    for (UINT32 family_index = 0; family_index < family_count; ++family_index) {
        if (cancelled && cancelled()) {
            return;
        }
        ComPtr<IDWriteFontFamily> dw_family;
        if (FAILED(collection->GetFontFamily(family_index, &dw_family)) || !dw_family) {
            continue;
        }
        ComPtr<IDWriteLocalizedStrings> family_names;
        std::wstring family_name;
        if (SUCCEEDED(dw_family->GetFamilyNames(&family_names)) && family_names) {
            family_name = localized_string(family_names.Get(), locale, ui_locale, L"en-us");
        }
        if (family_name.empty()) {
            continue;
        }

        FontFamily family;
        family.name = family_name;
        family.source = source;

        std::set<std::wstring> seen_faces;
        const UINT32 font_count = dw_family->GetFontCount();
        for (UINT32 font_index = 0; font_index < font_count; ++font_index) {
            if (cancelled && cancelled()) {
                return;
            }
            ComPtr<IDWriteFont> dw_font;
            if (FAILED(dw_family->GetFont(font_index, &dw_font)) || !dw_font) {
                continue;
            }

            // DirectWrite adds synthetic oblique (and sometimes bold) entries for faces that
            // do not exist on disk. Listing them would duplicate every upright style.
            if (dw_font->GetSimulations() != DWRITE_FONT_SIMULATIONS_NONE) {
                continue;
            }

            FontVariant variant;
            variant.weight = dw_font->GetWeight();
            variant.style = dw_font->GetStyle();
            variant.stretch = dw_font->GetStretch();
            variant.simulated = false;

            ComPtr<IDWriteLocalizedStrings> face_names;
            if (SUCCEEDED(dw_font->GetFaceNames(&face_names)) && face_names) {
                variant.face_name = localized_string(face_names.Get(), locale, ui_locale, L"en-us");
            }
            variant.full_name = informational_string(
                dw_font.Get(), DWRITE_INFORMATIONAL_STRING_FULL_NAME, locale, ui_locale);
            variant.postscript_name =
                informational_string(dw_font.Get(), DWRITE_INFORMATIONAL_STRING_POSTSCRIPT_NAME,
                                     locale, ui_locale);
            if (variant.full_name.empty()) {
                variant.full_name =
                    variant.face_name.empty() || variant.face_name == L"Regular"
                        ? family.name
                        : family.name + L" " + variant.face_name;
            }

            const std::wstring face_key =
                std::to_wstring(static_cast<int>(variant.weight)) + L"|" +
                std::to_wstring(static_cast<int>(variant.style)) + L"|" +
                std::to_wstring(static_cast<int>(variant.stretch)) + L"|" +
                lowercase(variant.face_name);
            if (!seen_faces.insert(face_key).second) {
                continue;
            }

            variant.file_path = variant_path(dw_font.Get(), variant.face_index);
            if (ComPtr<IDWriteFontFace> face; SUCCEEDED(dw_font->CreateFontFace(&face)) && face) {
                read_axes(face.Get(), locale, ui_locale, variant);
            }

            fill_metadata(dw_font.Get(), locale, ui_locale, family);
            family.variants.push_back(std::move(variant));
        }

        if (family.variants.empty()) {
            continue;
        }

        const auto style_rank = [](DWRITE_FONT_STYLE style) {
            switch (style) {
            case DWRITE_FONT_STYLE_ITALIC:
                return 2;
            case DWRITE_FONT_STYLE_OBLIQUE:
                return 1;
            case DWRITE_FONT_STYLE_NORMAL:
            default:
                return 0;
            }
        };
        std::stable_sort(family.variants.begin(), family.variants.end(),
                         [&](const FontVariant& left, const FontVariant& right) {
                             if (left.weight != right.weight) {
                                 return left.weight < right.weight;
                             }
                             if (left.style != right.style) {
                                 return style_rank(left.style) < style_rank(right.style);
                             }
                             if (left.stretch != right.stretch) {
                                 return left.stretch < right.stretch;
                             }
                             return lowercase(left.face_name) < lowercase(right.face_name);
                         });

        if (source == FontSource::System) {
            bool all_user_paths = true;
            for (const FontVariant& variant : family.variants) {
                if (variant.file_path.empty() || !is_user_font_path(variant.file_path)) {
                    all_user_paths = false;
                    break;
                }
            }
            family.per_user = all_user_paths;
        }

        library.families.push_back(std::move(family));
    }
}

} // namespace

std::wstring family_key(const FontFamily& family) {
    return std::wstring(family.source == FontSource::System ? L"s:" : L"f:") +
           lowercase(family.name);
}

FontLibrary build_font_library(const ScanRequest& request, const CancelCheck& cancelled) {
    FontLibrary library;
    if (cancelled && cancelled()) {
        return library;
    }
    // Prefer the interface language for names, then the user's Windows locale, then English.
    const std::wstring locale = request.language == Language::Spanish ? L"es-es" : L"en-us";
    const std::wstring ui_locale = user_locale_name();

    ComPtr<IDWriteFactory> factory;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(factory.GetAddressOf()))) ||
        !factory) {
        return library;
    }

    ComPtr<IDWriteFontCollection> system_collection;
    if (SUCCEEDED(factory->GetSystemFontCollection(&system_collection, FALSE)) &&
        system_collection) {
        enumerate_collection(system_collection.Get(), FontSource::System, locale, ui_locale,
                             library, cancelled);
        if (cancelled && cancelled()) {
            return FontLibrary{};
        }
        library.system_collection = system_collection;
    }

    const std::vector<std::wstring> loose_files =
        expand_font_sources(request.loose_sources, cancelled);
    if (cancelled && cancelled()) {
        return FontLibrary{};
    }
    if (!loose_files.empty()) {
        ComPtr<IDWriteFontCollection> file_collection;
        if (create_file_collection(factory.Get(), loose_files, file_collection,
                                   &library.rejected_files, cancelled)) {
            enumerate_collection(file_collection.Get(), FontSource::File, locale, ui_locale,
                                 library, cancelled);
            if (cancelled && cancelled()) {
                return FontLibrary{};
            }
            library.loose_collection = file_collection;
            for (const std::wstring& file : loose_files) {
                const bool rejected =
                    std::any_of(library.rejected_files.begin(), library.rejected_files.end(),
                                [&](const std::wstring& skipped) { return same_path(file, skipped); });
                if (!rejected) {
                    library.loaded_files.push_back(file);
                }
            }
        } else if (cancelled && cancelled()) {
            return FontLibrary{};
        } else {
            library.rejected_files = loose_files;
        }
    }
    if (cancelled && cancelled()) {
        return FontLibrary{};
    }

    std::stable_sort(library.families.begin(), library.families.end(),
                     [](const FontFamily& left, const FontFamily& right) {
                         const std::wstring left_key = lowercase(left.name);
                         const std::wstring right_key = lowercase(right.name);
                         if (left_key != right_key) {
                             return left_key < right_key;
                         }
                         if (left.source != right.source) {
                             return left.source == FontSource::System;
                         }
                         return left.name < right.name;
                     });
    return library;
}

} // namespace ut::core
