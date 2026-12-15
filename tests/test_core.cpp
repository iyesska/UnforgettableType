#include "core/fonts/font_collection.h"
#include "core/fonts/font_css.h"
#include "core/fonts/font_files.h"
#include "core/fonts/font_install.h"
#include "core/storage/settings.h"
#include "core/text/format.h"
#include "core/text/localization.h"
#include "core/text/utf8.h"

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const char* expression, int line) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::cout << "FAIL line " << line << ": " << expression << "\n";
    }
}

#define CHECK(expression) check((expression), #expression, __LINE__)

std::filesystem::path make_scratch_directory() {
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() /
        (L"unforgettable-type-tests-" + std::to_wstring(GetCurrentProcessId()));
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    std::filesystem::create_directories(directory, error);
    return directory;
}

void touch_file(const std::filesystem::path& path, const char* contents = "x") {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << contents;
}

bool registry_get(HKEY root, const std::wstring& subkey, const std::wstring& name,
                  std::wstring& data) {
    data.clear();
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS ||
        key == nullptr) {
        return false;
    }
    DWORD type = 0;
    DWORD size = 0;
    bool found =
        RegQueryValueExW(key, name.c_str(), nullptr, &type, nullptr, &size) == ERROR_SUCCESS;
    if (found && (type == REG_SZ || type == REG_EXPAND_SZ) && size > 0) {
        std::wstring buffer(static_cast<std::size_t>(size) / sizeof(wchar_t), L'\0');
        DWORD read = size;
        if (RegQueryValueExW(key, name.c_str(), nullptr, &type,
                             reinterpret_cast<BYTE*>(buffer.data()), &read) == ERROR_SUCCESS) {
            while (!buffer.empty() && buffer.back() == L'\0') {
                buffer.pop_back();
            }
            data = std::move(buffer);
        } else {
            found = false;
        }
    }
    RegCloseKey(key);
    return found;
}

void registry_set(HKEY root, const std::wstring& subkey, const std::wstring& name,
                  const std::wstring& data) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(root, subkey.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS ||
        key == nullptr) {
        return;
    }
    const DWORD bytes = static_cast<DWORD>((data.size() + 1) * sizeof(wchar_t));
    RegSetValueExW(key, name.c_str(), 0, REG_SZ, reinterpret_cast<const BYTE*>(data.c_str()),
                   bytes);
    RegCloseKey(key);
}

std::size_t registry_value_count(HKEY root, const std::wstring& subkey) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS ||
        key == nullptr) {
        return 0;
    }
    DWORD values = 0;
    RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &values, nullptr,
                     nullptr, nullptr, nullptr);
    RegCloseKey(key);
    return static_cast<std::size_t>(values);
}

void test_utf8_and_format() {
    using namespace ut::core;
    CHECK(lowercase(L"Manrope ExtraBold") == L"manrope extrabold");
    CHECK(trim(L"  hola \t\r\n") == L"hola");
    CHECK(trim(L" \t ") == L"");
    CHECK(starts_with_ci(L"Source Code Pro", L"source"));
    CHECK(!starts_with_ci(L"Source", L"Source Code"));
    CHECK(contains_ci(L"Unforgettable Type", L"TABLE type"));
    CHECK(!contains_ci(L"abc", L"abcd"));
    CHECK(contains_ci(L"abc", L""));

    const std::string utf8 = narrow(L"Tipografía española");
    CHECK(widen(utf8) == L"Tipografía española");
    CHECK(narrow(L"") == "");
    CHECK(widen("") == L"");

    CHECK(format_uint(0) == L"0");
    CHECK(format_uint(1234567890ULL) == L"1234567890");

    const std::wstring long_path =
        L"C:\\Users\\someone\\AppData\\Local\\Microsoft\\Windows\\Fonts\\VeryLongFontFileName-Regular.ttf";
    const std::wstring shortened = shorten_path_middle(long_path, 32);
    CHECK(shortened.size() <= 32);
    CHECK(shortened.find(L'…') != std::wstring::npos);
    CHECK(shorten_path_middle(L"short.ttf", 32) == L"short.ttf");

    CHECK(file_name_of(L"C:\\Fonts\\Manrope-Regular.ttf") == L"Manrope-Regular.ttf");
    CHECK(file_name_of(L"plain.ttf") == L"plain.ttf");
    CHECK(strip_extension(L"Manrope-Regular.ttf") == L"Manrope-Regular");
    CHECK(strip_extension(L"noextension") == L"noextension");
    CHECK(strip_extension(L".hidden") == L".hidden");
}

void test_localization() {
    using namespace ut::core;
    set_language(Language::English);
    CHECK(tr(L"LIBRARY") == L"LIBRARY");
    CHECK(effective_locale() == std::wstring(L"en-us"));
    CHECK(count_text(1, L"{} font", L"{} fonts") == L"1 font");
    CHECK(count_text(3, L"{} font", L"{} fonts") == L"3 fonts");
    CHECK(tr(L"Installing {}…", { L"Manrope" }) == L"Installing Manrope…");

    set_language(Language::Spanish);
    CHECK(tr(L"LIBRARY") == L"BIBLIOTECA");
    CHECK(tr(L"Favorites") == L"Favoritas");
    CHECK(tr(L"TEXT PREVIEW") == L"VISTA PREVIA DEL TEXTO");
    CHECK(effective_locale() == std::wstring(L"es-es"));
    CHECK(count_text(1, L"{} style", L"{} styles") == L"1 estilo");
    CHECK(count_text(5, L"{} style", L"{} styles") == L"5 estilos");
    CHECK(tr(L"{} px", { L"48" }) == L"48 px");
    CHECK(tr(L"Library ready: {}", { L"3 fuentes" }) == L"Biblioteca lista: 3 fuentes");
    CHECK(tr(L"Texto sin traducir") == L"Texto sin traducir");

    set_language(Language::English);
}

void test_font_files() {
    using namespace ut::core;
    CHECK(is_font_file_path(L"Manrope-Regular.ttf"));
    CHECK(is_font_file_path(L"C:\\Fonts\\Family.OTF"));
    CHECK(is_font_file_path(L"collection.ttc"));
    CHECK(is_font_file_path(L"collection.otc"));
    CHECK(!is_font_file_path(L"readme.txt"));
    CHECK(!is_font_file_path(L"ttf"));

    CHECK(canonical_path(L"") == L"");
    const std::wstring canonical = canonical_path(L"C:/Fonts//Manrope.ttf");
    CHECK(canonical == L"C:\\Fonts\\Manrope.ttf");
    CHECK(same_path(L"C:\\Fonts\\Manrope.ttf", L"c:/fonts/MANROPE.TTF"));
    CHECK(!same_path(L"C:\\Fonts\\A.ttf", L"C:\\Fonts\\B.ttf"));
    CHECK(!same_path(L"", L""));

    const std::wstring fonts_dir = per_user_fonts_dir();
    CHECK(!fonts_dir.empty());
    CHECK(fonts_dir.ends_with(L"\\Microsoft\\Windows\\Fonts"));
    CHECK(is_inside_directory(fonts_dir + L"\\Manrope-Regular.ttf", fonts_dir));
    CHECK(!is_inside_directory(fonts_dir + L"-other\\Manrope-Regular.ttf", fonts_dir));
    CHECK(!is_inside_directory(fonts_dir, fonts_dir));
    CHECK(!is_inside_directory(L"", fonts_dir));
    CHECK(is_user_font_path(fonts_dir + L"\\Manrope-Regular.ttf"));
    CHECK(!is_user_font_path(L"C:\\Windows\\Fonts\\arial.ttf"));

    const std::filesystem::path scratch = make_scratch_directory();
    touch_file(scratch / L"b.ttf");
    touch_file(scratch / L"a.otf");
    touch_file(scratch / L"notes.txt");
    touch_file(scratch / L"nested" / L"c.ttc");
    touch_file(scratch / L".hidden" / L"ignored.ttf");

    const std::vector<std::wstring> expanded = expand_font_sources(
        { (scratch / L"a.otf").wstring(), scratch.wstring(), (scratch / L"missing.ttf").wstring() });
    CHECK(expanded.size() == 3);
    bool has_a = false;
    bool has_b = false;
    bool has_c = false;
    bool has_hidden = false;
    for (const std::wstring& path : expanded) {
        const std::wstring name = lowercase(file_name_of(path));
        has_a = has_a || name == L"a.otf";
        has_b = has_b || name == L"b.ttf";
        has_c = has_c || name == L"c.ttc";
        has_hidden = has_hidden || name == L"ignored.ttf";
    }
    CHECK(has_a);
    CHECK(has_b);
    CHECK(has_c);
    CHECK(!has_hidden);
    CHECK(expand_font_sources({ (scratch / L"notes.txt").wstring() }).empty());

    // A cancelled scan stops before touching the next source and yields no result.
    CHECK(expand_font_sources({ scratch.wstring() }, [] { return true; }).empty());
    bool cancel_armed = false;
    const std::vector<std::wstring> cancelled = expand_font_sources(
        { (scratch / L"a.otf").wstring(), (scratch / L"b.ttf").wstring() },
        [&] {
            const bool stop = cancel_armed;
            cancel_armed = true;
            return stop;
        });
    CHECK(cancelled.empty());

    std::error_code error;
    std::filesystem::remove_all(scratch, error);
}

void test_font_css() {
    using namespace ut::core;
    CHECK(css_quote(L"Manrope") == L"\"Manrope\"");
    CHECK(css_quote(L"Say \"hi\"") == L"\"Say \\\"hi\\\"\"");
    CHECK(css_url_from_path(L"C:\\Fonts\\My Font.otf") ==
          L"file:///C:/Fonts/My%20Font.otf");
    CHECK(css_url_from_path(L"\\\\server\\share\\My Fonts\\A.ttf") ==
          L"file://server/share/My%20Fonts/A.ttf");
    CHECK(css_url_from_path(L"\\\\?\\C:\\Fonts\\A.ttf") == L"file:///C:/Fonts/A.ttf");
    CHECK(css_url_from_path(L"\\\\?\\UNC\\server\\share\\A.ttf") ==
          L"file://server/share/A.ttf");
    CHECK(css_url_from_path(L"C:\\Fuentes\\A\u00F1o.ttf") ==
          L"file:///C:/Fuentes/A%C3%B1o.ttf");
    CHECK(css_quote(L"a\nb") == L"\"a\\a b\"");
    CHECK(css_font_format(L"Regular.otf") == L"opentype");
    CHECK(css_font_format(L"Regular.OTF") == L"opentype");
    CHECK(css_font_format(L"Regular.ttf") == L"truetype");
    CHECK(css_font_format(L"Regular.woff2") == L"truetype");
    CHECK(css_font_style(DWRITE_FONT_STYLE_ITALIC) == L"italic");
    CHECK(css_font_style(DWRITE_FONT_STYLE_OBLIQUE) == L"oblique");
    CHECK(css_font_style(DWRITE_FONT_STYLE_NORMAL) == L"normal");
    CHECK(css_font_stretch(DWRITE_FONT_STRETCH_ULTRA_CONDENSED) == L"ultra-condensed");
    CHECK(css_font_stretch(DWRITE_FONT_STRETCH_EXTRA_CONDENSED) == L"extra-condensed");
    CHECK(css_font_stretch(DWRITE_FONT_STRETCH_CONDENSED) == L"condensed");
    CHECK(css_font_stretch(DWRITE_FONT_STRETCH_SEMI_CONDENSED) == L"semi-condensed");
    CHECK(css_font_stretch(DWRITE_FONT_STRETCH_NORMAL) == L"normal");
    CHECK(css_font_stretch(DWRITE_FONT_STRETCH_SEMI_EXPANDED) == L"semi-expanded");
    CHECK(css_font_stretch(DWRITE_FONT_STRETCH_EXPANDED) == L"expanded");
    CHECK(css_font_stretch(DWRITE_FONT_STRETCH_EXTRA_EXPANDED) == L"extra-expanded");
    CHECK(css_font_stretch(DWRITE_FONT_STRETCH_ULTRA_EXPANDED) == L"ultra-expanded");

    FontFamily family;
    family.name = L"Manrope";
    family.source = FontSource::File;
    FontVariant regular;
    regular.face_name = L"Regular";
    regular.full_name = L"Manrope Regular";
    regular.postscript_name = L"Manrope-Regular";
    regular.weight = DWRITE_FONT_WEIGHT_REGULAR;
    regular.style = DWRITE_FONT_STYLE_NORMAL;
    regular.file_path = L"C:\\Fonts\\Manrope-Regular.ttf";
    family.variants.push_back(regular);

    FontVariant bold;
    bold.face_name = L"Bold";
    bold.full_name = L"Manrope Bold";
    bold.weight = DWRITE_FONT_WEIGHT_BOLD;
    bold.style = DWRITE_FONT_STYLE_NORMAL;
    bold.file_path = L"C:\\Fonts\\Manrope-Bold.otf";
    family.variants.push_back(bold);

    const std::wstring css = build_font_css(family);
    CHECK(css.find(L"/* Manrope · 2 styles */") != std::wstring::npos);
    CHECK(css.find(L"@font-face {") != std::wstring::npos);
    CHECK(css.find(L"font-family: \"Manrope\";") != std::wstring::npos);
    CHECK(css.find(L"src: local(\"Manrope-Regular\"), url(\"file:///C:/Fonts/Manrope-Regular.ttf\") "
                   L"format(\"truetype\");") != std::wstring::npos);
    CHECK(css.find(L"font-weight: 400;") != std::wstring::npos);
    CHECK(css.find(L"font-weight: 700;") != std::wstring::npos);
    CHECK(css.find(L"format(\"opentype\");") != std::wstring::npos);
    CHECK(css.find(L"font-style: normal;") != std::wstring::npos);
    CHECK(css.find(L"  font-stretch: normal;") != std::wstring::npos);
    CHECK(css.find(L"  font-display: swap;") != std::wstring::npos);
    CHECK(css.find(L".specimen {\n  font-family: \"Manrope\", sans-serif;\n}") !=
          std::wstring::npos);

    // Installed families resolve by local name only: a file:/// URL into C:\Windows\Fonts is
    // not a usable web source.
    FontFamily installed = family;
    installed.name = L"Installed Only";
    installed.source = FontSource::System;
    installed.variants[0].file_path = L"C:\\Windows\\Fonts\\Manrope-Regular.ttf";
    const std::wstring installed_css = build_font_css(installed);
    CHECK(installed_css.find(L"url(") == std::wstring::npos);
    CHECK(installed_css.find(L"src: local(\"Manrope-Regular\");") != std::wstring::npos);

    // Collections cannot be loaded through @font-face url(), and names/comments must not be
    // able to break out of the generated CSS.
    FontFamily collection_family;
    collection_family.name = L"Evil */ Family\nName";
    collection_family.source = FontSource::File;
    FontVariant collection_face;
    collection_face.face_name = L"Regular";
    collection_face.full_name = L"Evil /* Bold";
    collection_face.postscript_name = L"Evil-Bold";
    collection_face.stretch = DWRITE_FONT_STRETCH_CONDENSED;
    collection_face.file_path = L"\\\\server\\share\\Evil Bold.ttc";
    collection_family.variants.push_back(collection_face);
    const std::wstring collection_css = build_font_css(collection_family);
    CHECK(collection_css.find(L"url(") == std::wstring::npos);
    CHECK(collection_css.find(L"src: local(\"Evil-Bold\");") != std::wstring::npos);
    CHECK(collection_css.find(L"font-stretch: condensed;") != std::wstring::npos);
    CHECK(collection_css.starts_with(L"/* Evil *\\/ Family Name \u00B7 1 style */\n"));
    CHECK(collection_css.find(L"  /* Evil /* Bold */\n") != std::wstring::npos);
    CHECK(collection_css.find(L"font-family: \"Evil */ Family\\a Name\";") !=
          std::wstring::npos);

    FontFamily local_only;
    local_only.name = L"Local Only";
    FontVariant local_variant;
    local_variant.face_name = L"Italic";
    local_variant.weight = DWRITE_FONT_WEIGHT_MEDIUM;
    local_variant.style = DWRITE_FONT_STYLE_ITALIC;
    local_only.variants.push_back(local_variant);
    const std::wstring local_css = build_font_css(local_only);
    CHECK(local_css.find(L"src: local(\"Local Only Italic\");") != std::wstring::npos);
    CHECK(local_css.find(L"url(") == std::wstring::npos);
    CHECK(local_css.find(L"font-style: italic;") != std::wstring::npos);
}

void test_font_install_helpers() {
    using namespace ut::core;

    FontFamily family;
    family.name = L"Manrope";

    FontVariant regular;
    regular.face_name = L"Regular";
    regular.full_name = L"Manrope Regular";
    regular.file_path = L"C:\\Fonts\\Manrope-Regular.ttf";
    CHECK(font_registry_value_name(regular, family) == L"Manrope Regular (TrueType)");

    FontVariant otf;
    otf.full_name = L"Manrope Bold";
    otf.file_path = L"C:\\Fonts\\Manrope-Bold.OTF";
    CHECK(font_registry_value_name(otf, family) == L"Manrope Bold (OpenType)");

    FontVariant fallback;
    fallback.face_name = L"Regular";
    fallback.file_path = L"C:\\Fonts\\Regular.ttf";
    CHECK(font_registry_value_name(fallback, family) == L"Manrope (TrueType)");

    FontVariant bold_fallback;
    bold_fallback.face_name = L"Bold";
    bold_fallback.file_path = L"C:\\Fonts\\Bold.ttf";
    CHECK(font_registry_value_name(bold_fallback, family) == L"Manrope Bold (TrueType)");

    family.variants = { regular, regular, otf };
    family.variants[1].file_path = L"c:/fonts/MANROPE-REGULAR.TTF";
    const std::vector<std::wstring> files = unique_family_files(family);
    CHECK(files.size() == 2);
    CHECK(files[0] == L"C:\\Fonts\\Manrope-Regular.ttf");
    CHECK(files[1] == L"C:\\Fonts\\Manrope-Bold.OTF");

    FontFamily system_family = family;
    system_family.source = FontSource::System;
    std::wstring error;
    CHECK(!install_family_for_user(system_family, error));
    CHECK(!error.empty());
    error.clear();
    CHECK(!uninstall_family_for_user(system_family, error));
    CHECK(!error.empty());
}

void test_font_install_flow() {
    using namespace ut::core;
    const std::filesystem::path scratch = make_scratch_directory();
    const std::filesystem::path source_dir = scratch / L"Source";
    const std::filesystem::path fonts_dir = scratch / L"Fonts";
    std::error_code error;
    std::filesystem::create_directories(source_dir, error);

    const std::filesystem::path manrope =
        std::filesystem::path(UT_ASSETS_DIR) / L"Manrope-Regular.ttf";
    CHECK(std::filesystem::exists(manrope));
    const std::filesystem::path font_a = source_dir / L"TestSans-Regular.ttf";
    const std::filesystem::path font_b = source_dir / L"TestSans-Bold.ttf";
    std::filesystem::copy_file(manrope, font_a, std::filesystem::copy_options::overwrite_existing,
                               error);
    CHECK(!error);
    std::filesystem::copy_file(manrope, font_b, std::filesystem::copy_options::overwrite_existing,
                               error);
    CHECK(!error);

    const std::wstring subkey =
        L"Software\\UnforgettableType\\Tests\\fonts-" + std::to_wstring(GetCurrentProcessId());
    const std::wstring missing_subkey = subkey + L"-missing";
    RegDeleteTreeW(HKEY_CURRENT_USER, subkey.c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, missing_subkey.c_str());
    const FontInstallScope scope{ fonts_dir.wstring(), subkey };

    const auto make_family = [](std::wstring name,
                                std::vector<std::pair<std::wstring, std::wstring>> variants) {
        FontFamily family;
        family.name = std::move(name);
        family.source = FontSource::File;
        for (auto& [full_name, path] : variants) {
            FontVariant variant;
            variant.face_name = L"Regular";
            variant.full_name = full_name;
            variant.file_path = path;
            family.variants.push_back(std::move(variant));
        }
        return family;
    };

    // Install copies the file, registers it, and a second install is idempotent; one uninstall
    // then removes both the file and the registry value.
    {
        FontFamily family = make_family(
            L"UT Flow Sans", { { L"UT Flow Sans Regular", font_a.wstring() } });
        std::wstring install_error;
        CHECK(install_family_for_user(family, scope, install_error));
        CHECK(install_error.empty());
        const std::wstring destination = (fonts_dir / L"TestSans-Regular.ttf").wstring();
        CHECK(std::filesystem::exists(destination));
        std::wstring data;
        CHECK(registry_get(HKEY_CURRENT_USER, subkey, L"UT Flow Sans Regular (TrueType)", data));
        CHECK(same_path(data, destination));

        CHECK(install_family_for_user(family, scope, install_error));
        CHECK(install_error.empty());
        CHECK(registry_value_count(HKEY_CURRENT_USER, subkey) == 1);

        FontFamily installed = family;
        installed.source = FontSource::System;
        installed.per_user = true;
        installed.variants[0].file_path = destination;
        CHECK(uninstall_family_for_user(installed, scope, install_error));
        CHECK(install_error.empty());
        CHECK(!std::filesystem::exists(destination));
        CHECK(registry_value_count(HKEY_CURRENT_USER, subkey) == 0);
    }

    // A failure half way through (missing second file) rolls back the copied file, the registry
    // value and the loaded resource.
    {
        FontFamily broken = make_family(
            L"UT Rollback Sans",
            { { L"UT Rollback Sans Regular", font_a.wstring() },
              { L"UT Rollback Sans Bold", (source_dir / L"Missing-Bold.ttf").wstring() } });
        std::wstring install_error;
        CHECK(!install_family_for_user(broken, scope, install_error));
        CHECK(!install_error.empty());
        CHECK(!std::filesystem::exists(fonts_dir / L"TestSans-Regular.ttf"));
        CHECK(registry_value_count(HKEY_CURRENT_USER, subkey) == 0);
        CHECK(std::filesystem::exists(font_a));
    }

    // A pre-existing registry value with the same display name is never overwritten or deleted
    // by a failed install: the new value gets a suffix and rollback removes only that suffix.
    {
        const std::wstring existing_data = L"C:\\Existing\\Protected.ttf";
        registry_set(HKEY_CURRENT_USER, subkey, L"UT Protected Regular (TrueType)", existing_data);
        FontFamily broken = make_family(
            L"UT Protected",
            { { L"UT Protected Regular", font_a.wstring() },
              { L"UT Protected Bold", (source_dir / L"Missing-Bold.ttf").wstring() } });
        std::wstring install_error;
        CHECK(!install_family_for_user(broken, scope, install_error));
        std::wstring data;
        CHECK(registry_get(HKEY_CURRENT_USER, subkey, L"UT Protected Regular (TrueType)", data));
        CHECK(data == existing_data);
        CHECK(!registry_get(HKEY_CURRENT_USER, subkey, L"UT Protected Regular (TrueType) 2", data));
        CHECK(registry_value_count(HKEY_CURRENT_USER, subkey) == 1);
        CHECK(!std::filesystem::exists(fonts_dir / L"TestSans-Regular.ttf"));
        RegDeleteTreeW(HKEY_CURRENT_USER, subkey.c_str());
    }

    // A failed re-install of an already installed family leaves the working install untouched.
    {
        FontFamily working =
            make_family(L"UT Working", { { L"UT Working Regular", font_a.wstring() } });
        std::wstring install_error;
        CHECK(install_family_for_user(working, scope, install_error));
        const std::wstring destination = (fonts_dir / L"TestSans-Regular.ttf").wstring();
        CHECK(std::filesystem::exists(destination));

        FontFamily broken_reinstall = make_family(
            L"UT Working",
            { { L"UT Working Regular", font_a.wstring() },
              { L"UT Working Bold", (source_dir / L"Missing-Bold.ttf").wstring() } });
        CHECK(!install_family_for_user(broken_reinstall, scope, install_error));
        CHECK(!install_error.empty());
        CHECK(std::filesystem::exists(destination));
        std::wstring data;
        CHECK(registry_get(HKEY_CURRENT_USER, subkey, L"UT Working Regular (TrueType)", data));
        CHECK(same_path(data, destination));

        FontFamily installed = working;
        installed.source = FontSource::System;
        installed.per_user = true;
        installed.variants[0].file_path = destination;
        CHECK(uninstall_family_for_user(installed, scope, install_error));
        CHECK(!std::filesystem::exists(destination));
        CHECK(registry_value_count(HKEY_CURRENT_USER, subkey) == 0);
    }

    // Two faces that map to the same display name get distinct registry value names.
    {
        FontFamily duplicate = make_family(
            L"UT Dup", { { L"UT Dup", font_a.wstring() }, { L"UT Dup", font_b.wstring() } });
        std::wstring install_error;
        CHECK(install_family_for_user(duplicate, scope, install_error));
        std::wstring data;
        CHECK(registry_get(HKEY_CURRENT_USER, subkey, L"UT Dup (TrueType)", data));
        CHECK(same_path(data, (fonts_dir / L"TestSans-Regular.ttf").wstring()));
        CHECK(registry_get(HKEY_CURRENT_USER, subkey, L"UT Dup (TrueType) 2", data));
        CHECK(same_path(data, (fonts_dir / L"TestSans-Bold.ttf").wstring()));

        FontFamily installed = duplicate;
        installed.source = FontSource::System;
        installed.per_user = true;
        installed.variants[0].file_path = (fonts_dir / L"TestSans-Regular.ttf").wstring();
        installed.variants[1].file_path = (fonts_dir / L"TestSans-Bold.ttf").wstring();
        CHECK(uninstall_family_for_user(installed, scope, install_error));
        CHECK(install_error.empty());
        CHECK(!std::filesystem::exists(fonts_dir / L"TestSans-Regular.ttf"));
        CHECK(!std::filesystem::exists(fonts_dir / L"TestSans-Bold.ttf"));
        CHECK(registry_value_count(HKEY_CURRENT_USER, subkey) == 0);
    }

    // Uninstall recognizes registry values that store only the file name, not the full path.
    {
        const std::wstring bare_name = L"UT Bare-Regular.ttf";
        touch_file(fonts_dir / bare_name, "not a real font");
        registry_set(HKEY_CURRENT_USER, subkey, L"UT Bare Regular (TrueType)", bare_name);
        FontFamily bare;
        bare.name = L"UT Bare";
        bare.source = FontSource::System;
        bare.per_user = true;
        FontVariant variant;
        variant.full_name = L"UT Bare Regular";
        variant.file_path = (fonts_dir / bare_name).wstring();
        bare.variants.push_back(variant);
        std::wstring uninstall_error;
        CHECK(uninstall_family_for_user(bare, scope, uninstall_error));
        CHECK(uninstall_error.empty());
        CHECK(!std::filesystem::exists(fonts_dir / bare_name));
        CHECK(registry_value_count(HKEY_CURRENT_USER, subkey) == 0);
    }

    // A missing registry key is not an error: the orphaned file in the user fonts folder can
    // still be removed.
    {
        touch_file(fonts_dir / L"UT Orphan-Regular.ttf", "x");
        FontFamily orphan;
        orphan.name = L"UT Orphan";
        orphan.source = FontSource::System;
        orphan.per_user = true;
        FontVariant variant;
        variant.full_name = L"UT Orphan Regular";
        variant.file_path = (fonts_dir / L"UT Orphan-Regular.ttf").wstring();
        orphan.variants.push_back(variant);
        std::wstring uninstall_error;
        const FontInstallScope missing_scope{ fonts_dir.wstring(), missing_subkey };
        CHECK(uninstall_family_for_user(orphan, missing_scope, uninstall_error));
        CHECK(uninstall_error.empty());
        CHECK(!std::filesystem::exists(fonts_dir / L"UT Orphan-Regular.ttf"));
    }

    // Files outside the user fonts folder are refused even when the family claims per_user.
    {
        FontFamily outside;
        outside.name = L"UT Outside";
        outside.source = FontSource::System;
        outside.per_user = true;
        FontVariant variant;
        variant.full_name = L"UT Outside Regular";
        variant.file_path = font_a.wstring();
        outside.variants.push_back(variant);
        std::wstring uninstall_error;
        CHECK(!uninstall_family_for_user(outside, scope, uninstall_error));
        CHECK(!uninstall_error.empty());
        CHECK(std::filesystem::exists(font_a));
    }

    RegDeleteTreeW(HKEY_CURRENT_USER, subkey.c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, missing_subkey.c_str());
    // Remove the empty parents this test created; RegDeleteKey only succeeds when empty.
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\UnforgettableType\\Tests");
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\UnforgettableType");
    std::filesystem::remove_all(scratch, error);
}

void test_settings() {
    using namespace ut::core;
    const std::filesystem::path scratch = make_scratch_directory();
    const std::wstring path = (scratch / L"settings.ini").wstring();

    Settings defaults = load_settings(path);
    CHECK(defaults.theme == ThemeMode::System);
    CHECK(defaults.language == Language::System);
    CHECK(defaults.preview_text == kDefaultPreviewText);
    CHECK(defaults.specimen_size == kDefaultSpecimenSize);
    CHECK(defaults.loose_sources.empty());
    CHECK(defaults.favorites.empty());
    CHECK(!defaults.has_window_position);
    CHECK(default_settings_path().ends_with(L"\\UnforgettableType\\settings.ini"));

    Settings settings;
    settings.theme = ThemeMode::Light;
    settings.language = Language::Spanish;
    settings.preview_text = L"Tipografía rápida: Ñandú";
    settings.specimen_size = 72;
    settings.maximized = true;
    settings.window_x = 120;
    settings.window_y = 80;
    settings.window_width = 1280;
    settings.window_height = 820;
    settings.loose_sources = { L"C:\\Fonts\\Manrope-Regular.ttf", L"D:\\Type Faces" };
    settings.favorites = { L"s:segoe ui", L"f:manrope" };
    CHECK(save_settings(path, settings));

    const Settings loaded = load_settings(path);
    CHECK(loaded.theme == ThemeMode::Light);
    CHECK(loaded.language == Language::Spanish);
    CHECK(loaded.preview_text == L"Tipografía rápida: Ñandú");
    CHECK(loaded.specimen_size == 72);
    CHECK(loaded.maximized);
    CHECK(loaded.window_x == 120);
    CHECK(loaded.window_y == 80);
    CHECK(loaded.window_width == 1280);
    CHECK(loaded.window_height == 820);
    CHECK(loaded.has_window_position);
    CHECK(loaded.loose_sources.size() == 2);
    CHECK(loaded.loose_sources[0] == L"C:\\Fonts\\Manrope-Regular.ttf");
    CHECK(loaded.loose_sources[1] == L"D:\\Type Faces");
    CHECK(loaded.favorites.size() == 2);
    CHECK(loaded.favorites[0] == L"s:segoe ui");
    CHECK(loaded.favorites[1] == L"f:manrope");
    CHECK(!std::filesystem::exists(std::filesystem::path(path + L".tmp")));

    // Sample text keeps its exact characters: outer spaces, quotes, backslashes, tabs and line
    // breaks survive a save/load round trip, and overwriting replaces the previous file.
    {
        Settings free_form = loaded;
        free_form.preview_text = L"  Leading and trailing  ";
        CHECK(save_settings(path, free_form));
        CHECK(load_settings(path).preview_text == L"  Leading and trailing  ");

        free_form.preview_text = L"Line 1\nLine \"2\" \\ end\t!";
        CHECK(save_settings(path, free_form));
        CHECK(load_settings(path).preview_text == L"Line 1\nLine \"2\" \\ end\t!");
        CHECK(!std::filesystem::exists(std::filesystem::path(path + L".tmp")));
    }

    const std::filesystem::path hand_written = scratch / L"hand.ini";
    {
        std::ofstream file(hand_written, std::ios::binary | std::ios::trunc);
        file << "# comment\n[App]\nTheme = Dark\nLanguage = Spanish\npreview_text = Hola (mundo)\n"
                "specimen_size = 999\nmaximized = true\n[Loose]\nsource = C:\\Fonts\n"
                "[Favorites]\nkey = s:arial\n";
    }
    const Settings parsed = load_settings(hand_written.wstring());
    CHECK(parsed.theme == ThemeMode::Dark);
    CHECK(parsed.language == Language::Spanish);
    CHECK(parsed.preview_text == L"Hola (mundo)");
    CHECK(parsed.specimen_size == kMaxSpecimenSize);
    CHECK(parsed.maximized);
    CHECK(parsed.loose_sources.size() == 1);
    CHECK(parsed.favorites.size() == 1);
    CHECK(parsed.favorites[0] == L"s:arial");
    CHECK(!parsed.has_window_position);

    CHECK(!save_settings(L"", settings));
    CHECK(!load_settings(L"").has_window_position);

    std::error_code error;
    std::filesystem::remove_all(scratch, error);
}

void test_font_collection_helpers() {
    using namespace ut::core;
    CHECK(localized_string(nullptr, L"en-us", L"es-es", L"en-us").empty());
    CHECK(font_file_path(nullptr).empty());
    Microsoft::WRL::ComPtr<IDWriteFontCollection> collection;
    std::vector<std::wstring> rejected;
    CHECK(!create_file_collection(nullptr, { L"C:\\Fonts\\Manrope-Regular.ttf" }, collection,
                                  &rejected));
    CHECK(collection.Get() == nullptr);
    rejected.clear();
    CHECK(!create_file_collection(nullptr, {}, collection, &rejected));
    CHECK(rejected.empty());
}

} // namespace

int main() {
    test_utf8_and_format();
    test_localization();
    test_font_files();
    test_font_css();
    test_font_install_helpers();
    test_font_install_flow();
    test_settings();
    test_font_collection_helpers();
    std::cout << g_checks << " checks, " << g_failures << " failures\n";
    return g_failures == 0 ? 0 : 1;
}
