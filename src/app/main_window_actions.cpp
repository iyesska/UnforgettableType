#include "app/main_window_internal.h"

#include "core/fonts/font_css.h"
#include "core/fonts/font_files.h"
#include "core/fonts/font_install.h"
#include "core/storage/settings.h"
#include "core/text/format.h"
#include "core/text/localization.h"
#include "core/text/utf8.h"
#include "platform/windows/system_theme.h"

#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace ut::app {

using namespace detail;

namespace {

int theme_choice_from_mode(core::ThemeMode mode) {
    switch (mode) {
    case core::ThemeMode::Dark:
        return 1;
    case core::ThemeMode::Light:
        return 2;
    case core::ThemeMode::System:
    default:
        return 0;
    }
}

core::ThemeMode theme_mode_from_choice(int choice) {
    if (choice == 1) {
        return core::ThemeMode::Dark;
    }
    if (choice == 2) {
        return core::ThemeMode::Light;
    }
    return core::ThemeMode::System;
}

int language_choice_from_mode(core::Language language) {
    switch (language) {
    case core::Language::English:
        return 1;
    case core::Language::Spanish:
        return 2;
    case core::Language::System:
    default:
        return 0;
    }
}

core::Language language_from_choice(int choice) {
    if (choice == 1) {
        return core::Language::English;
    }
    if (choice == 2) {
        return core::Language::Spanish;
    }
    return core::Language::System;
}

bool pick_paths(HWND owner, bool folders, std::vector<std::wstring>& paths) {
    paths.clear();
    ComPtr<IFileOpenDialog> picker;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(picker.GetAddressOf()))) ||
        !picker) {
        return false;
    }
    DWORD options = 0;
    if (FAILED(picker->GetOptions(&options))) {
        return false;
    }
    if (folders) {
        options |= FOS_PICKFOLDERS | FOS_ALLOWMULTISELECT | FOS_FORCEFILESYSTEM |
                   FOS_PATHMUSTEXIST;
    } else {
        options |= FOS_FILEMUSTEXIST | FOS_ALLOWMULTISELECT | FOS_FORCEFILESYSTEM;
    }
    picker->SetOptions(options);
    if (!folders) {
        const std::wstring font_label = core::tr(L"Font files");
        const std::wstring all_label = core::tr(L"All files");
        const COMDLG_FILTERSPEC filters[] = {
            { font_label.c_str(), L"*.ttf;*.otf;*.ttc;*.otc" },
            { all_label.c_str(), L"*.*" },
        };
        picker->SetFileTypes(2, filters);
        picker->SetFileTypeIndex(1);
    }
    const std::wstring title =
        folders ? core::tr(L"Add folder\u2026") : core::tr(L"Add fonts\u2026");
    picker->SetTitle(title.c_str());
    if (FAILED(picker->Show(owner))) {
        return false;
    }
    ComPtr<IShellItemArray> results;
    if (FAILED(picker->GetResults(results.GetAddressOf())) || !results) {
        return false;
    }
    DWORD count = 0;
    results->GetCount(&count);
    for (DWORD index = 0; index < count; ++index) {
        ComPtr<IShellItem> item;
        if (FAILED(results->GetItemAt(index, item.GetAddressOf())) || !item) {
            continue;
        }
        PWSTR path = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path != nullptr) {
            paths.emplace_back(path);
            CoTaskMemFree(path);
        }
    }
    return true;
}

} // namespace

core::ThemeMode MainWindow::EffectiveTheme() const {
    return theme_override_.value_or(settings_.theme);
}

core::Language MainWindow::EffectiveLanguage() const {
    return language_override_.value_or(settings_.language);
}

bool MainWindow::UseDarkTheme() const {
    switch (EffectiveTheme()) {
    case core::ThemeMode::Dark:
        return true;
    case core::ThemeMode::Light:
        return false;
    case core::ThemeMode::System:
    default:
        return !platform::system_prefers_light_theme();
    }
}

void MainWindow::ApplyTheme() {
    theme_ = ui::make_theme(!UseDarkTheme(), platform::system_uses_high_contrast());
    dialog_.SetTheme(theme_);
    UpdateSearchEditStyle();
    if (window_ != nullptr) {
        const BOOL dark = theme_.dark ? TRUE : FALSE;
        DwmSetWindowAttribute(window_, 20, &dark, sizeof(dark));
    }
    InvalidateAll();
}

void MainWindow::ApplyLanguage() {
    core::set_language(EffectiveLanguage());
    UpdateSearchEditStyle();
    Layout();
    InvalidateAll();
}

void MainWindow::SaveSettings() {
    if (window_ != nullptr) {
        settings_.maximized = IsZoomed(window_) != FALSE;
        if (IsZoomed(window_) == FALSE && IsIconic(window_) == FALSE) {
            RECT rect{};
            GetWindowRect(window_, &rect);
            UINT dpi = GetDpiForWindow(window_);
            if (dpi == 0) {
                dpi = 96;
            }
            const float scale = static_cast<float>(dpi) / 96.0f;
            settings_.window_x = static_cast<int>(std::lround(static_cast<float>(rect.left) / scale));
            settings_.window_y = static_cast<int>(std::lround(static_cast<float>(rect.top) / scale));
            settings_.window_width =
                static_cast<int>(std::lround(static_cast<float>(rect.right - rect.left) / scale));
            settings_.window_height =
                static_cast<int>(std::lround(static_cast<float>(rect.bottom - rect.top) / scale));
            settings_.has_window_position = true;
        }
    }
    settings_.favorites.assign(favorites_.begin(), favorites_.end());
    core::save_settings(settings_path_, settings_);
}

const core::FontFamily* MainWindow::CurrentFamily() const {
    if (selected_visible_ < 0 ||
        static_cast<std::size_t>(selected_visible_) >= visible_.size()) {
        return nullptr;
    }
    const int family_index = visible_[static_cast<std::size_t>(selected_visible_)];
    if (family_index < 0 || static_cast<std::size_t>(family_index) >= library_.families.size()) {
        return nullptr;
    }
    return &library_.families[static_cast<std::size_t>(family_index)];
}

const core::FontVariant* MainWindow::CurrentVariant() const {
    const core::FontFamily* family = CurrentFamily();
    if (family == nullptr || family->variants.empty()) {
        return nullptr;
    }
    const int index = std::clamp(variant_index_, 0, static_cast<int>(family->variants.size()) - 1);
    return &family->variants[static_cast<std::size_t>(index)];
}

IDWriteFontCollection* MainWindow::CollectionFor(core::FontSource source) const {
    if (source == core::FontSource::System) {
        return renderer_.system_collection();
    }
    return loose_collection_.Get();
}

ui::SpecimenStyle MainWindow::SpecimenStyleFor(const core::FontFamily& family,
                                               const core::FontVariant& variant,
                                               IDWriteFontCollection* collection) const {
    ui::SpecimenStyle style;
    style.collection = collection;
    style.family = family.name;
    style.weight = variant.weight;
    style.style = variant.style;
    style.stretch = variant.stretch;
    return style;
}

int MainWindow::DefaultVariantIndex(const core::FontFamily& family) {
    if (family.variants.empty()) {
        return 0;
    }
    int best_index = 0;
    int best_score = INT_MAX;
    for (int index = 0; index < static_cast<int>(family.variants.size()); ++index) {
        const core::FontVariant& variant = family.variants[static_cast<std::size_t>(index)];
        int score = std::abs(static_cast<int>(variant.weight) - 400);
        if (variant.style != DWRITE_FONT_STYLE_NORMAL) {
            score += 400;
        }
        if (variant.stretch != DWRITE_FONT_STRETCH_NORMAL) {
            score += 100;
        }
        if (variant.simulated) {
            score += 30;
        }
        if (score < best_score) {
            best_score = score;
            best_index = index;
        }
    }
    return best_index;
}

const core::FontVariant* MainWindow::DefaultVariant(const core::FontFamily& family) const {
    if (family.variants.empty()) {
        return nullptr;
    }
    return &family.variants[static_cast<std::size_t>(DefaultVariantIndex(family))];
}

bool MainWindow::IsFavorite(const core::FontFamily& family) const {
    return favorites_.count(core::family_key(family)) != 0;
}

void MainWindow::StartFontScan() {
    if (window_ == nullptr) {
        return;
    }
    scanning_ = true;
    ++scan_generation_;
    core::ScanRequest request;
    request.loose_sources = settings_.loose_sources;
    request.language = core::effective_language();
    font_loader_.Request(std::move(request), scan_generation_);
    if (library_.families.empty()) {
        UpdateDefaultStatus();
    }
    InvalidateAll();
}

void MainWindow::UpdateDefaultStatus() {
    if (scanning_ && library_.families.empty()) {
        default_status_ = core::tr(L"Reading fonts\u2026");
        return;
    }
    if (library_.families.empty()) {
        default_status_ = core::tr(L"No fonts in the library.");
        return;
    }
    default_status_ =
        core::count_text(library_.families.size(), L"{} font", L"{} fonts");
    if (!library_.loaded_files.empty()) {
        default_status_ += L"  \u00B7  " +
                           core::count_text(library_.loaded_files.size(), L"{} file",
                                            L"{} files");
    }
}

void MainWindow::OnFontsReady() {
    std::uint64_t generation = 0;
    core::FontLibrary result;
    if (!font_loader_.TakeResult(generation, result)) {
        return;
    }
    if (generation != scan_generation_) {
        return;
    }
    const bool first_load = !library_loaded_;
    library_ = std::move(result);
    library_loaded_ = true;
    scanning_ = false;

    renderer_.SetSystemCollection(std::move(library_.system_collection));
    loose_collection_ = std::move(library_.loose_collection);
    UpdateDefaultStatus();
    RefreshFilter(selected_key_);

    if (!options_.select_family.empty()) {
        const std::wstring wanted = core::lowercase(core::trim(options_.select_family));
        options_.select_family.clear();
        for (const core::FontFamily& family : library_.families) {
            if (core::lowercase(family.name) == wanted) {
                SelectFamilyByKey(core::family_key(family));
                break;
            }
        }
    }

    if (!library_.rejected_files.empty()) {
        ShowStatus(core::count_text(
            library_.rejected_files.size(),
            L"{} font file was skipped because Windows could not read it.",
            L"{} font files were skipped because Windows could not read them."));
    } else if (library_.families.empty()) {
        if (first_load) {
            ShowStatus(core::tr(L"No fonts in the library."));
        }
    } else if (first_load) {
        ShowStatus(core::tr(L"Library ready: {}",
                            { core::count_text(library_.families.size(), L"{} font",
                                               L"{} fonts") }));
    }
    InvalidateAll();
}

void MainWindow::OnActionDone() {
    if (action_thread_.joinable()) {
        action_thread_.join();
    }
    bool succeeded = false;
    std::wstring error;
    bool uninstall = false;
    std::wstring family_name;
    {
        std::lock_guard<std::mutex> lock(action_mutex_);
        succeeded = action_succeeded_;
        error = action_error_;
        uninstall = action_uninstall_;
        family_name = action_family_name_;
    }
    action_busy_ = false;

    if (succeeded) {
        const std::wstring old_key =
            std::wstring(uninstall ? L"s:" : L"f:") + core::lowercase(family_name);
        const std::wstring new_key =
            std::wstring(uninstall ? L"f:" : L"s:") + core::lowercase(family_name);
        if (favorites_.erase(old_key) != 0) {
            favorites_.insert(new_key);
            settings_.favorites.assign(favorites_.begin(), favorites_.end());
            core::save_settings(settings_path_, settings_);
        }
        selected_key_ = new_key;
        ShowStatus(uninstall ? core::tr(L"{} was uninstalled.", { family_name })
                             : core::tr(L"{} was installed for your account.", { family_name }));
        StartFontScan();
    } else {
        const std::wstring message =
            error.empty() ? core::tr(L"The font could not be saved.") : error;
        ShowStatus(message);
        ShowMessage(core::tr(uninstall ? L"Could not uninstall font" : L"Could not install font"),
                    message);
    }
}

void MainWindow::RefreshFilter(const std::wstring& keep_key) {
    const core::FontFamily* previous = CurrentFamily();
    std::wstring wanted = keep_key;
    if (wanted.empty() && previous != nullptr) {
        wanted = core::family_key(*previous);
    }
    const std::wstring previous_key = selected_key_;
    const bool had_previous = previous != nullptr;
    const int old_position = selected_visible_;

    visible_.clear();
    const std::wstring needle = core::lowercase(core::trim(search_query_));
    for (std::size_t index = 0; index < library_.families.size(); ++index) {
        const core::FontFamily& family = library_.families[index];
        bool matches = false;
        switch (filter_) {
        case Filter::All:
            matches = true;
            break;
        case Filter::Installed:
            matches = family.source == core::FontSource::System;
            break;
        case Filter::Files:
            matches = family.source == core::FontSource::File;
            break;
        case Filter::Favorites:
            matches = IsFavorite(family);
            break;
        }
        if (!matches) {
            continue;
        }
        if (!needle.empty()) {
            bool hit = core::contains_ci(family.name, needle) ||
                       core::contains_ci(family.foundry, needle) ||
                       core::contains_ci(family.designer, needle);
            if (!hit) {
                for (const core::FontVariant& variant : family.variants) {
                    if (core::contains_ci(variant.face_name, needle) ||
                        core::contains_ci(variant.full_name, needle)) {
                        hit = true;
                        break;
                    }
                }
            }
            if (!hit) {
                continue;
            }
        }
        visible_.push_back(static_cast<int>(index));
    }

    int new_visible = -1;
    if (!visible_.empty()) {
        if (!wanted.empty()) {
            for (std::size_t index = 0; index < visible_.size(); ++index) {
                const core::FontFamily& family =
                    library_.families[static_cast<std::size_t>(visible_[index])];
                if (core::family_key(family) == wanted) {
                    new_visible = static_cast<int>(index);
                    break;
                }
            }
        }
        if (new_visible < 0) {
            new_visible = std::clamp(old_position, 0, static_cast<int>(visible_.size()) - 1);
        }
    }

    if (new_visible >= 0) {
        const core::FontFamily& family =
            library_.families[static_cast<std::size_t>(visible_[static_cast<std::size_t>(new_visible)])];
        const std::wstring key = core::family_key(family);
        const bool changed_family =
            !had_previous || key != previous_key || selected_visible_ < 0;
        selected_visible_ = new_visible;
        selected_key_ = key;
        if (changed_family) {
            variant_index_ = DefaultVariantIndex(family);
            detail_scroll_ = 0;
        } else {
            variant_index_ = std::clamp(
                variant_index_, 0, std::max(0, static_cast<int>(family.variants.size()) - 1));
        }
    } else {
        selected_visible_ = -1;
        selected_key_.clear();
        variant_index_ = 0;
        detail_scroll_ = 0;
    }
    list_scroll_ = std::clamp(list_scroll_, 0, MaxListScroll());
    BuildDetailLayout();
}

void MainWindow::SelectVisible(int index, bool keep_variant, bool scroll_into_view) {
    if (visible_.empty()) {
        selected_visible_ = -1;
        selected_key_.clear();
        variant_index_ = 0;
        BuildDetailLayout();
        InvalidateAll();
        return;
    }
    index = std::clamp(index, 0, static_cast<int>(visible_.size()) - 1);
    const core::FontFamily& family =
        library_.families[static_cast<std::size_t>(visible_[static_cast<std::size_t>(index)])];
    const std::wstring key = core::family_key(family);
    const bool changed = key != selected_key_ || selected_visible_ != index;
    selected_visible_ = index;
    selected_key_ = key;
    if (!keep_variant || changed) {
        variant_index_ = DefaultVariantIndex(family);
    }
    if (scroll_into_view) {
        const D2D1_RECT_F row = RowRect(index);
        constexpr float kMargin = 8.0f;
        const float view_top = list_rect_.top;
        const float view_bottom = list_rect_.bottom;
        if (row.top < view_top + kMargin) {
            list_scroll_ = std::clamp(
                list_scroll_ + static_cast<int>(std::floor(row.top - view_top - kMargin)), 0,
                MaxListScroll());
        } else if (row.bottom > view_bottom - kMargin) {
            list_scroll_ = std::clamp(
                list_scroll_ + static_cast<int>(std::ceil(row.bottom - view_bottom + kMargin)), 0,
                MaxListScroll());
        }
    }
    if (changed) {
        detail_scroll_ = 0;
        BuildDetailLayout();
    }
    InvalidateAll();
}

void MainWindow::SelectFamilyByKey(const std::wstring& key) {
    if (key.empty()) {
        return;
    }
    for (std::size_t index = 0; index < visible_.size(); ++index) {
        const core::FontFamily& family =
            library_.families[static_cast<std::size_t>(visible_[index])];
        if (core::family_key(family) == key) {
            SelectVisible(static_cast<int>(index), false, true);
            return;
        }
    }
    for (const core::FontFamily& family : library_.families) {
        if (core::family_key(family) == key) {
            filter_ = Filter::All;
            search_query_.clear();
            SetSearchEditText(L"");
            PositionSearchEdit();
            list_scroll_ = 0;
            RefreshFilter(key);
            SelectVisible(selected_visible_, false, true);
            InvalidateAll();
            return;
        }
    }
}

void MainWindow::AddSources(const std::vector<std::wstring>& paths) {
    if (window_ == nullptr || paths.empty()) {
        return;
    }
    std::vector<std::wstring> accepted;
    for (const std::wstring& raw : paths) {
        const std::wstring canonical = core::canonical_path(core::trim(raw));
        if (canonical.empty()) {
            continue;
        }
        const DWORD attributes = GetFileAttributesW(canonical.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            continue;
        }
        const bool is_directory = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (!is_directory && !core::is_font_file_path(canonical)) {
            continue;
        }
        accepted.push_back(canonical);
    }
    if (accepted.empty()) {
        ShowMessage(core::tr(L"Could not add fonts"),
                    core::tr(L"Nothing to add: those paths hold no TTF, OTF, TTC or OTC fonts."));
        return;
    }
    bool changed = false;
    for (const std::wstring& path : accepted) {
        bool exists = false;
        for (const std::wstring& existing : settings_.loose_sources) {
            if (core::same_path(existing, path)) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            settings_.loose_sources.push_back(path);
            changed = true;
        }
    }
    if (!changed) {
        ShowStatus(core::tr(L"Those fonts are already in your library."));
        return;
    }
    SaveSettings();
    ShowStatus(core::tr(L"Rescanning fonts\u2026"));
    StartFontScan();
}

void MainWindow::AddFontsDialog() {
    if (window_ == nullptr) {
        return;
    }
    std::vector<std::wstring> paths;
    if (pick_paths(window_, false, paths)) {
        AddSources(paths);
    }
}

void MainWindow::AddFolderDialog() {
    if (window_ == nullptr) {
        return;
    }
    std::vector<std::wstring> paths;
    if (pick_paths(window_, true, paths)) {
        AddSources(paths);
    }
}

void MainWindow::RunAction(Action action) {
    switch (action) {
    case Action::None:
        break;
    case Action::AddFonts:
        AddFontsDialog();
        break;
    case Action::AddFolder:
        AddFolderDialog();
        break;
    case Action::Refresh:
        ShowStatus(core::tr(L"Rescanning fonts\u2026"));
        StartFontScan();
        break;
    case Action::SampleText:
        EditSampleText();
        break;
    case Action::Settings:
        OpenSettings();
        break;
    case Action::Install:
        if (show_uninstall_button_) {
            ConfirmUninstall();
        } else {
            ConfirmInstall();
        }
        break;
    case Action::CopyCss:
        CopyCss();
        break;
    case Action::Favorite:
        ToggleFavorite();
        break;
    case Action::Reveal:
        RevealSelected();
        break;
    }
}

void MainWindow::EditSampleText() {
    if (window_ == nullptr || dialog_.open()) {
        return;
    }
    DialogSpec spec;
    spec.kind = DialogKind::Input;
    spec.title = core::tr(L"Edit sample text");
    spec.primary_label = core::tr(L"Save");
    spec.cancel_label = core::tr(L"Cancel");
    spec.initial_text = settings_.preview_text.empty() ? std::wstring(core::kDefaultPreviewText)
                                                       : settings_.preview_text;
    spec.hint = core::tr(L"The sample text appears in every specimen.");
    dialog_.SetTheme(theme_);
    dialog_.Show(spec, [this](const DialogResult& result) {
        if (!result.confirmed) {
            return;
        }
        settings_.preview_text =
            result.text.empty() ? std::wstring(core::kDefaultPreviewText) : result.text;
        SaveSettings();
        BuildDetailLayout();
        ShowStatus(core::tr(L"Sample text updated."));
        InvalidateAll();
    });
}

void MainWindow::OpenSettings() {
    if (window_ == nullptr || dialog_.open()) {
        return;
    }
    DialogSpec spec;
    spec.kind = DialogKind::Settings;
    spec.title = core::tr(L"Settings");
    spec.primary_label = core::tr(L"Done");
    spec.cancel_label = core::tr(L"Cancel");
    if (theme_override_.has_value()) {
        spec.theme_choice = theme_choice_from_mode(*theme_override_);
    } else {
        spec.theme_choice = theme_choice_from_mode(settings_.theme);
    }
    if (language_override_.has_value()) {
        spec.language_choice = language_choice_from_mode(*language_override_);
    } else {
        spec.language_choice = language_choice_from_mode(settings_.language);
    }
    dialog_.SetTheme(theme_);
    dialog_.Show(spec, [this](const DialogResult& result) {
        if (!result.confirmed) {
            return;
        }
        const core::Language previous_effective = core::effective_language();
        theme_override_.reset();
        language_override_.reset();
        settings_.theme = theme_mode_from_choice(result.theme_choice);
        settings_.language = language_from_choice(result.language_choice);
        core::set_language(settings_.language);
        const bool language_changed = core::effective_language() != previous_effective;
        SaveSettings();
        ApplyLanguage();
        ApplyTheme();
        if (language_changed) {
            StartFontScan();
        }
        InvalidateAll();
    });
}

void MainWindow::ToggleFavorite() {
    const core::FontFamily* family = CurrentFamily();
    if (family == nullptr) {
        return;
    }
    const std::wstring key = core::family_key(*family);
    if (favorites_.erase(key) != 0) {
        ShowStatus(core::tr(L"Removed from favorites."));
    } else {
        favorites_.insert(key);
        ShowStatus(core::tr(L"Added to favorites."));
    }
    settings_.favorites.assign(favorites_.begin(), favorites_.end());
    core::save_settings(settings_path_, settings_);
    if (filter_ == Filter::Favorites) {
        RefreshFilter(selected_key_);
    }
    InvalidateAll();
}

void MainWindow::CopyCss() {
    const core::FontFamily* family = CurrentFamily();
    if (family == nullptr || window_ == nullptr) {
        return;
    }
    const std::wstring css = core::build_font_css(*family);
    if (OpenClipboard(window_) == FALSE) {
        ShowStatus(core::tr(L"The CSS could not be copied to the clipboard."));
        return;
    }
    bool copied = false;
    if (EmptyClipboard() != FALSE) {
        const std::size_t bytes = (css.size() + 1) * sizeof(wchar_t);
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (memory != nullptr) {
            void* data = GlobalLock(memory);
            if (data != nullptr) {
                std::memcpy(data, css.c_str(), bytes);
                GlobalUnlock(memory);
                if (SetClipboardData(CF_UNICODETEXT, memory) != nullptr) {
                    copied = true;
                } else {
                    GlobalFree(memory);
                }
            } else {
                GlobalFree(memory);
            }
        }
    }
    CloseClipboard();
    ShowStatus(copied ? core::tr(L"CSS copied to the clipboard.")
                      : core::tr(L"The CSS could not be copied to the clipboard."));
}

void MainWindow::RevealSelected() {
    const core::FontFamily* family = CurrentFamily();
    if (family == nullptr) {
        return;
    }
    std::wstring path;
    if (const core::FontVariant* variant = CurrentVariant()) {
        path = variant->file_path;
    }
    if (path.empty()) {
        for (const core::FontVariant& variant : family->variants) {
            if (!variant.file_path.empty()) {
                path = variant.file_path;
                break;
            }
        }
    }
    if (path.empty()) {
        ShowStatus(core::tr(L"This font has no file on disk to show."));
        return;
    }
    PIDLIST_ABSOLUTE item = nullptr;
    if (SUCCEEDED(SHParseDisplayName(path.c_str(), nullptr, &item, 0, nullptr)) &&
        item != nullptr) {
        SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
        CoTaskMemFree(item);
        return;
    }
    const std::size_t slash = path.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        const std::wstring folder = path.substr(0, slash);
        ShellExecuteW(window_, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

void MainWindow::ConfirmInstall() {
    const core::FontFamily* family = CurrentFamily();
    if (family == nullptr || family->source != core::FontSource::File || action_busy_ ||
        dialog_.open()) {
        return;
    }
    auto copy = std::make_shared<core::FontFamily>(*family);
    DialogSpec spec;
    spec.kind = DialogKind::Confirm;
    spec.title = core::tr(L"Install font");
    spec.message = core::tr(
        L"Install {} for your Windows account? Its font files are copied to your user fonts folder and registered under your account. Other users on this PC are not affected.",
        { copy->name });
    spec.footnote = core::tr(L"Only fonts installed for your account can be removed from this app later.");
    spec.primary_label = core::tr(L"Install");
    spec.cancel_label = core::tr(L"Cancel");
    dialog_.SetTheme(theme_);
    dialog_.Show(spec, [this, copy](const DialogResult& result) {
        if (result.confirmed) {
            RunFontOperation(copy, false);
        }
    });
}

void MainWindow::ConfirmUninstall() {
    const core::FontFamily* family = CurrentFamily();
    if (family == nullptr || !family->per_user || action_busy_ || dialog_.open()) {
        return;
    }
    auto copy = std::make_shared<core::FontFamily>(*family);
    DialogSpec spec;
    spec.kind = DialogKind::Confirm;
    spec.title = core::tr(L"Uninstall font");
    spec.message = core::tr(
        L"Uninstall {} from your Windows account? Its font files are deleted from your user fonts folder and apps that use it will fall back to another typeface.",
        { copy->name });
    spec.footnote = core::tr(L"This app cannot restore the files after deleting them.");
    spec.primary_label = core::tr(L"Uninstall");
    spec.cancel_label = core::tr(L"Keep");
    spec.destructive = true;
    dialog_.SetTheme(theme_);
    dialog_.Show(spec, [this, copy](const DialogResult& result) {
        if (result.confirmed) {
            RunFontOperation(copy, true);
        }
    });
}

void MainWindow::RunFontOperation(const std::shared_ptr<core::FontFamily>& family,
                                  bool uninstall) {
    if (family == nullptr || window_ == nullptr) {
        return;
    }
    if (action_busy_) {
        return;
    }
    if (action_thread_.joinable()) {
        action_thread_.join();
    }
    action_busy_ = true;
    {
        std::lock_guard<std::mutex> lock(action_mutex_);
        action_uninstall_ = uninstall;
        action_family_name_ = family->name;
        action_succeeded_ = false;
        action_error_.clear();
    }
    ShowStatus(uninstall ? core::tr(L"Uninstalling {}\u2026", { family->name })
                         : core::tr(L"Installing {}\u2026", { family->name }));
    const HWND window = window_;
    action_thread_ = std::thread([this, window, family, uninstall] {
        std::wstring error;
        const bool ok = uninstall ? core::uninstall_family_for_user(*family, error)
                                  : core::install_family_for_user(*family, error);
        {
            std::lock_guard<std::mutex> lock(action_mutex_);
            action_succeeded_ = ok;
            action_error_ = error;
        }
        PostMessageW(window, kActionDoneMessage, 0, 0);
    });
}

void MainWindow::ShowMessage(const std::wstring& title, const std::wstring& message) {
    if (window_ == nullptr || dialog_.open()) {
        return;
    }
    DialogSpec spec;
    spec.kind = DialogKind::Message;
    spec.title = title;
    spec.message = message;
    spec.primary_label = core::tr(L"Close");
    dialog_.SetTheme(theme_);
    dialog_.Show(spec, [](const DialogResult&) {});
}

void MainWindow::ShowStatus(std::wstring message) {
    status_message_ = std::move(message);
    status_started_ = GetTickCount();
    if (window_ != nullptr) {
        SetTimer(window_, kStatusTimer, kStatusDurationMs, nullptr);
    }
    InvalidateAll();
}

void MainWindow::RefreshSearchFilter() {
    list_scroll_ = 0;
    RefreshFilter(selected_key_);
    InvalidateAll();
}

void MainWindow::SetFocusArea(FocusArea area) {
    focus_ = area;
    if (window_ != nullptr) {
        if (area == FocusArea::Search && search_edit_ != nullptr) {
            SetFocus(search_edit_);
        } else if (!dialog_.open()) {
            SetFocus(window_);
        }
    }
    InvalidateAll();
}

void MainWindow::CycleFocusArea(int delta) {
    const FocusArea order[] = { FocusArea::Search, FocusArea::List, FocusArea::Detail };
    int current = 0;
    for (int index = 0; index < 3; ++index) {
        if (order[index] == focus_) {
            current = index;
            break;
        }
    }
    const int next = ((current + delta) % 3 + 3) % 3;
    if (order[next] == FocusArea::Search) {
        FocusSearch();
    } else {
        SetFocusArea(order[next]);
    }
}

void MainWindow::FocusSearch() {
    SetFocusArea(FocusArea::Search);
    if (search_edit_ != nullptr) {
        const int length = GetWindowTextLengthW(search_edit_);
        SendMessageW(search_edit_, EM_SETSEL, static_cast<WPARAM>(length),
                     static_cast<LPARAM>(length));
        SendMessageW(search_edit_, EM_SCROLLCARET, 0, 0);
    }
    InvalidateAll();
}

void MainWindow::SetSearchQuery(std::wstring query) {
    if (query.size() > static_cast<std::size_t>(kSearchMaxLength)) {
        query.resize(static_cast<std::size_t>(kSearchMaxLength));
    }
    const bool changed = query != search_query_;
    if (changed) {
        search_query_ = std::move(query);
        list_scroll_ = 0;
    }
    SetSearchEditText(search_query_);
    PositionSearchEdit();
    if (changed) {
        RefreshFilter(selected_key_);
    }
    InvalidateAll();
}

void MainWindow::CreateSearchEdit() {
    if (window_ == nullptr || search_edit_ != nullptr) {
        return;
    }
    search_edit_ = CreateWindowExW(
        0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_LEFT | ES_AUTOHSCROLL, 0, 0, 10, 10,
        window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kSearchEditId)), instance_, nullptr);
    if (search_edit_ == nullptr) {
        return;
    }
    SetWindowSubclass(search_edit_, &MainWindow::SearchEditProc, 1,
                      reinterpret_cast<DWORD_PTR>(this));
    SendMessageW(search_edit_, EM_SETLIMITTEXT, static_cast<WPARAM>(kSearchMaxLength), 0);
    UpdateSearchEditStyle();
    PositionSearchEdit();
}

void MainWindow::UpdateSearchEditStyle() {
    if (search_edit_ == nullptr) {
        return;
    }
    if (search_edit_brush_ != nullptr) {
        DeleteObject(search_edit_brush_);
        search_edit_brush_ = nullptr;
    }
    search_edit_brush_ = CreateSolidBrush(to_gdi(theme_.content));

    UINT dpi = window_ != nullptr ? GetDpiForWindow(window_) : 0;
    if (dpi == 0) {
        dpi = 96;
    }
    if (search_edit_font_ == nullptr || search_edit_dpi_ != dpi) {
        HFONT old_font = search_edit_font_;
        const float scale = static_cast<float>(dpi) / 96.0f;
        search_edit_font_ = CreateFontW(
            -static_cast<int>(std::lround(12.5f * scale)), 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Manrope");
        if (search_edit_font_ != nullptr) {
            SendMessageW(search_edit_, WM_SETFONT,
                         reinterpret_cast<WPARAM>(search_edit_font_), TRUE);
        }
        if (old_font != nullptr && old_font != search_edit_font_) {
            DeleteObject(old_font);
        }
        search_edit_dpi_ = dpi;
    }

    const std::wstring cue = core::tr(L"Search fonts");
    SendMessageW(search_edit_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(cue.c_str()));
    SendMessageW(search_edit_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(0, 0));
    if (search_edit_brush_ != nullptr) {
        InvalidateRect(search_edit_, nullptr, TRUE);
    }
}

void MainWindow::PositionSearchEdit() {
    if (search_edit_ == nullptr || window_ == nullptr ||
        search_rect_.right <= search_rect_.left) {
        return;
    }
    UINT dpi = GetDpiForWindow(window_);
    if (dpi == 0) {
        dpi = 96;
    }
    if (search_edit_dpi_ != 0 && search_edit_dpi_ != dpi) {
        UpdateSearchEditStyle();
    }
    const float scale = static_cast<float>(dpi) / 96.0f;
    const D2D1_RECT_F text_rect = search_text_rect(search_rect_, !search_query_.empty());
    constexpr float kEditHeight = 22.0f;
    const float center_y = (search_rect_.top + search_rect_.bottom) * 0.5f;
    const float top = center_y - kEditHeight * 0.5f;
    const int x = static_cast<int>(std::lround(text_rect.left * scale));
    const int y = static_cast<int>(std::lround(top * scale));
    const int width =
        std::max(1, static_cast<int>(std::lround((text_rect.right - text_rect.left) * scale)));
    const int height =
        std::max(1, static_cast<int>(std::lround(kEditHeight * scale)));
    RECT current{};
    if (GetWindowRect(search_edit_, &current) != FALSE) {
        POINT origin{ current.left, current.top };
        ScreenToClient(window_, &origin);
        if (origin.x == x && origin.y == y && current.right - current.left == width &&
            current.bottom - current.top == height) {
            return;
        }
    }
    SetWindowPos(search_edit_, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

void MainWindow::UpdateSearchEditVisibility() {
    if (search_edit_ == nullptr || window_ == nullptr) {
        return;
    }
    ShowWindow(search_edit_, SW_SHOW);
}

std::wstring MainWindow::SearchEditText() const {
    if (search_edit_ == nullptr) {
        return {};
    }
    const int length = GetWindowTextLengthW(search_edit_);
    if (length <= 0) {
        return {};
    }
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    GetWindowTextW(search_edit_, text.data(), static_cast<int>(text.size()));
    text.resize(static_cast<std::size_t>(length));
    return text;
}

void MainWindow::SetSearchEditText(const std::wstring& text) {
    if (search_edit_ == nullptr) {
        return;
    }
    if (SearchEditText() == text) {
        return;
    }
    const bool previous_suppress = search_edit_suppress_;
    search_edit_suppress_ = true;
    SetWindowTextW(search_edit_, text.c_str());
    search_edit_suppress_ = previous_suppress;
}

bool MainWindow::HandleSearchEditKey(WPARAM key) {
    if (window_ == nullptr || dialog_.open()) {
        return false;
    }
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    if (alt) {
        return false;
    }
    if (ctrl) {
        if (key == 'F') {
            FocusSearch();
            return true;
        }
        if (key == 'E') {
            EditSampleText();
            return true;
        }
        if (key == VK_OEM_COMMA) {
            OpenSettings();
            return true;
        }
        if (key == 'O') {
            RunAction(shift ? Action::AddFolder : Action::AddFonts);
            return true;
        }
        if (key == 'I') {
            if (show_install_button_ || show_uninstall_button_) {
                RunAction(Action::Install);
            }
            return true;
        }
        if (key == 'D') {
            ToggleFavorite();
            return true;
        }
        if (key == VK_OEM_MINUS || key == VK_SUBTRACT) {
            SetSpecimenSize(settings_.specimen_size - 4);
            return true;
        }
        if (key == VK_OEM_PLUS || key == VK_ADD) {
            SetSpecimenSize(settings_.specimen_size + 4);
            return true;
        }
        if (key == 'A') {
            SendMessageW(search_edit_, EM_SETSEL, 0, -1);
            return true;
        }
        // Ctrl+C/V/X/Z stay with the native edit control.
        return false;
    }
    switch (key) {
    case VK_TAB:
        CycleFocusArea(shift ? -1 : 1);
        return true;
    case VK_ESCAPE:
        if (!search_query_.empty()) {
            SetSearchQuery(L"");
        } else {
            SetFocusArea(FocusArea::List);
        }
        return true;
    case VK_RETURN:
    case VK_UP:
    case VK_DOWN:
        if (!visible_.empty()) {
            SetFocusArea(FocusArea::List);
        }
        return true;
    case VK_F5:
        RunAction(Action::Refresh);
        return true;
    default:
        return false;
    }
}

LRESULT CALLBACK MainWindow::SearchEditProc(HWND window, UINT message, WPARAM wparam,
                                            LPARAM lparam, UINT_PTR subclass, DWORD_PTR ref) {
    (void)subclass;
    auto* self = reinterpret_cast<MainWindow*>(ref);
    if (self != nullptr) {
        if (message == WM_KEYDOWN) {
            if (self->HandleSearchEditKey(wparam)) {
                return 0;
            }
        } else if (message == WM_CHAR) {
            if (wparam == L'\r' || wparam == L'\n' || wparam == L'\t' || wparam == 27) {
                return 0;
            }
        } else if (message == WM_SETFOCUS) {
            self->focus_ = FocusArea::Search;
            self->InvalidateAll();
        } else if (message == WM_KILLFOCUS) {
            if (self->focus_ == FocusArea::Search) {
                self->focus_ = FocusArea::List;
                self->InvalidateAll();
            }
        } else if (message == WM_NCDESTROY) {
            RemoveWindowSubclass(window, &MainWindow::SearchEditProc, 1);
            if (self->search_edit_ == window) {
                self->search_edit_ = nullptr;
            }
        }
    }
    return DefSubclassProc(window, message, wparam, lparam);
}

void MainWindow::MoveSelection(int delta) {
    if (visible_.empty()) {
        return;
    }
    const int current = selected_visible_ < 0 ? 0 : selected_visible_;
    const int next = std::clamp(current + delta, 0, static_cast<int>(visible_.size()) - 1);
    SetFocusArea(FocusArea::List);
    SelectVisible(next, false, true);
}

void MainWindow::CycleVariant(int delta) {
    const core::FontFamily* family = CurrentFamily();
    if (family == nullptr || family->variants.empty()) {
        return;
    }
    const int count = static_cast<int>(family->variants.size());
    variant_index_ = ((variant_index_ + delta) % count + count) % count;
    BuildDetailLayout();
    InvalidateAll();
}

void MainWindow::ScrollListBy(int delta) {
    const int next = std::clamp(list_scroll_ + delta, 0, MaxListScroll());
    if (next != list_scroll_) {
        list_scroll_ = next;
        InvalidateAll();
    }
}

void MainWindow::ScrollDetailBy(int delta) {
    const int next = std::clamp(detail_scroll_ + delta, 0, MaxDetailScroll());
    if (next != detail_scroll_) {
        detail_scroll_ = next;
        InvalidateAll();
    }
}

void MainWindow::SetSpecimenSize(int size) {
    size = std::clamp(size, core::kMinSpecimenSize, core::kMaxSpecimenSize);
    if (size == settings_.specimen_size) {
        return;
    }
    settings_.specimen_size = size;
    BuildDetailLayout();
    InvalidateAll();
}

void MainWindow::SetFilter(Filter filter) {
    if (filter_ == filter) {
        return;
    }
    filter_ = filter;
    list_scroll_ = 0;
    RefreshFilter(selected_key_);
    InvalidateAll();
}

void MainWindow::ActivateRow(int visible_index) {
    SetFocusArea(FocusArea::List);
    SelectVisible(visible_index, false, true);
}

void MainWindow::FinishScreenshot() {
    if (!screenshot_pending_) {
        return;
    }
    screenshot_pending_ = false;
    if (window_ != nullptr && !options_.screenshot_path.empty()) {
        UpdateWindow(window_);
        CaptureWindowToPng(options_.screenshot_path);
    }
    if (window_ != nullptr) {
        DestroyWindow(window_);
        window_ = nullptr;
    }
}

void MainWindow::CaptureWindowToPng(const std::wstring& path) {
    RECT client{};
    GetClientRect(window_, &client);
    const int width = std::max(1L, client.right - client.left);
    const int height = std::max(1L, client.bottom - client.top);

    HDC window_dc = GetDC(window_);
    if (window_dc == nullptr) {
        return;
    }
    HDC memory_dc = CreateCompatibleDC(window_dc);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(window_dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bitmap == nullptr || bits == nullptr) {
        DeleteDC(memory_dc);
        ReleaseDC(window_, window_dc);
        return;
    }
    HGDIOBJ previous = SelectObject(memory_dc, bitmap);
    if (PrintWindow(window_, memory_dc, PW_CLIENTONLY | PW_RENDERFULLCONTENT) == FALSE) {
        BitBlt(memory_dc, 0, 0, width, height, window_dc, 0, 0, SRCCOPY);
    }
    GdiFlush();

    ComPtr<IWICImagingFactory> factory;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                     IID_PPV_ARGS(factory.GetAddressOf()));
    if (factory) {
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        if (SUCCEEDED(factory->CreateStream(stream.GetAddressOf())) &&
            SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
            SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr,
                                             encoder.GetAddressOf())) &&
            SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) &&
            SUCCEEDED(encoder->CreateNewFrame(frame.GetAddressOf(), nullptr)) && frame &&
            SUCCEEDED(frame->Initialize(nullptr))) {
            frame->SetSize(static_cast<UINT>(width), static_cast<UINT>(height));
            WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
            frame->SetPixelFormat(&format);
            frame->WritePixels(static_cast<UINT>(height), static_cast<UINT>(width) * 4,
                               static_cast<UINT>(width) * static_cast<UINT>(height) * 4,
                               static_cast<BYTE*>(bits));
            frame->Commit();
            encoder->Commit();
        }
    }

    SelectObject(memory_dc, previous);
    DeleteObject(bitmap);
    DeleteDC(memory_dc);
    ReleaseDC(window_, window_dc);
}

} // namespace ut::app
