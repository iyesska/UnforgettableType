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

    std::error_code error;
    std::filesystem::remove_all(scratch, error);
}

void test_font_css() {
    using namespace ut::core;
    CHECK(css_quote(L"Manrope") == L"\"Manrope\"");
    CHECK(css_quote(L"Say \"hi\"") == L"\"Say \\\"hi\\\"\"");
    CHECK(css_url_from_path(L"C:\\Fonts\\My Font.otf") ==
          L"file:///C:/Fonts/My%20Font.otf");
    CHECK(css_font_format(L"Regular.otf") == L"opentype");
    CHECK(css_font_format(L"Regular.OTF") == L"opentype");
    CHECK(css_font_format(L"Regular.ttf") == L"truetype");
    CHECK(css_font_format(L"Regular.woff2") == L"truetype");
    CHECK(css_font_style(DWRITE_FONT_STYLE_ITALIC) == L"italic");
    CHECK(css_font_style(DWRITE_FONT_STYLE_OBLIQUE) == L"oblique");
    CHECK(css_font_style(DWRITE_FONT_STYLE_NORMAL) == L"normal");

    FontFamily family;
    family.name = L"Manrope";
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
    CHECK(css.find(L"  font-display: swap;") != std::wstring::npos);
    CHECK(css.find(L".specimen {\n  font-family: \"Manrope\", sans-serif;\n}") !=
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
    test_settings();
    test_font_collection_helpers();
    std::cout << g_checks << " checks, " << g_failures << " failures\n";
    return g_failures == 0 ? 0 : 1;
}
