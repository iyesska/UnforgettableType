#pragma once

#include "app/dialog.h"
#include "core/fonts/font_loader.h"
#include "core/fonts/font_types.h"
#include "core/storage/settings.h"
#include "ui/components/title_bar.h"
#include "ui/rendering/renderer.h"
#include "ui/theme/theme.h"

#include <windows.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace ut::app {

struct StartupOptions {
    std::vector<std::wstring> paths;
    std::wstring screenshot_path;
    int screenshot_delay_ms = 1200;
    bool force_dark = false;
    bool force_light = false;
    bool force_english = false;
    bool force_spanish = false;
    std::wstring select_family;
};

class MainWindow {
public:
    MainWindow();
    ~MainWindow();

    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;

    bool Create(HINSTANCE instance, StartupOptions options, int show_command, std::wstring& error);
    int Run();

private:
    enum class Filter {
        All,
        Installed,
        Files,
        Favorites,
    };

    enum class FocusArea {
        Search,
        List,
        Detail,
    };

    enum class Action {
        None,
        AddFonts,
        AddFolder,
        Refresh,
        SampleText,
        Settings,
        Install,
        CopyCss,
        Favorite,
        Reveal,
    };

    enum class DragKind {
        None,
        ListScroll,
        DetailScroll,
        Slider,
    };

    struct SidebarItem {
        bool action = false;
        int index = 0; // Filter value or Action value
        D2D1_RECT_F rect{};
    };

    struct SidebarSection {
        std::wstring label;
        D2D1_RECT_F rect{};
    };

    struct ChipLayout {
        int variant_index = 0;
        D2D1_RECT_F rect{}; // detail content coordinates
    };

    struct TextRow {
        std::wstring key;
        std::wstring value;
        D2D1_RECT_F key_rect{};
        D2D1_RECT_F value_rect{};
    };

    struct AxisRow {
        std::wstring text;
        D2D1_RECT_F rect{};
    };

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT HandleMessage(UINT message, WPARAM wparam, LPARAM lparam);

    bool Initialize(std::wstring& error);
    void ApplyTheme();
    void ApplyLanguage();
    [[nodiscard]] bool UseDarkTheme() const;
    [[nodiscard]] core::ThemeMode EffectiveTheme() const;
    [[nodiscard]] core::Language EffectiveLanguage() const;
    void SaveSettings();

    // Font library.
    void StartFontScan();
    void OnFontsReady();
    void OnActionDone();
    void UpdateDefaultStatus();
    [[nodiscard]] const core::FontFamily* CurrentFamily() const;
    [[nodiscard]] const core::FontVariant* CurrentVariant() const;
    [[nodiscard]] IDWriteFontCollection* CollectionFor(core::FontSource source) const;
    [[nodiscard]] ui::SpecimenStyle SpecimenStyleFor(const core::FontFamily& family,
                                                     const core::FontVariant& variant,
                                                     IDWriteFontCollection* collection) const;
    [[nodiscard]] static int DefaultVariantIndex(const core::FontFamily& family);
    [[nodiscard]] const core::FontVariant* DefaultVariant(const core::FontFamily& family) const;
    [[nodiscard]] bool IsFavorite(const core::FontFamily& family) const;
    void RefreshFilter(const std::wstring& keep_key);
    void SelectVisible(int index, bool keep_variant, bool scroll_into_view);
    void SelectFamilyByKey(const std::wstring& key);

    // Layout and painting.
    void Layout();
    void BuildDetailLayout();
    void InvalidateAll();
    void Paint();
    void PaintSidebar();
    void PaintToolbar();
    void PaintList();
    void PaintListEmptyState(D2D1_RECT_F area);
    void PaintDetail();
    void PaintDetailScrollContent();
    void PaintActionBar();
    void PaintStatusBar();
    void PaintScrollbar(D2D1_RECT_F viewport, float content_height, int scroll, bool hovered);
    [[nodiscard]] D2D1_RECT_F DetailToWindow(D2D1_RECT_F content_rect) const;
    [[nodiscard]] D2D1_RECT_F RowRect(int visible_index) const;
    [[nodiscard]] int ListContentHeight() const;
    [[nodiscard]] int MaxListScroll() const;
    [[nodiscard]] int MaxDetailScroll() const;

    // Commands and actions.
    void RunAction(Action action);
    void AddFontsDialog();
    void AddFolderDialog();
    void AddSources(const std::vector<std::wstring>& paths);
    void EditSampleText();
    void OpenSettings();
    void ToggleFavorite();
    void CopyCss();
    void RevealSelected();
    void ConfirmInstall();
    void ConfirmUninstall();
    void RunFontOperation(const std::shared_ptr<core::FontFamily>& family, bool uninstall);
    void ShowMessage(const std::wstring& title, const std::wstring& message);
    void ShowStatus(std::wstring message);
    void RefreshSearchFilter();
    void SetFocusArea(FocusArea area);
    void CycleFocusArea(int delta);
    void FocusSearch();
    void SetSearchQuery(std::wstring query);
    void LayoutActionBar();
    void CreateSearchEdit();
    void UpdateSearchEditStyle();
    void PositionSearchEdit();
    void UpdateSearchEditVisibility();
    void SetSearchEditText(const std::wstring& text);
    [[nodiscard]] std::wstring SearchEditText() const;
    [[nodiscard]] bool HandleSearchEditKey(WPARAM key);
    static LRESULT CALLBACK SearchEditProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam,
                                           UINT_PTR subclass, DWORD_PTR ref);
    void MoveSelection(int delta);
    void CycleVariant(int delta);
    void ScrollListBy(int delta);
    void ScrollDetailBy(int delta);
    void SetSpecimenSize(int size);
    void SetFilter(Filter filter);
    void ActivateRow(int visible_index);
    void FinishScreenshot();
    void CaptureWindowToPng(const std::wstring& path);
    bool OnKeyDown(WPARAM key);

    // Hit testing.
    [[nodiscard]] int SidebarHitTest(float x, float y) const; // index into sidebar_items_, -1
    [[nodiscard]] int RowHitTest(float x, float y) const;
    [[nodiscard]] int ChipHitTest(float x, float y) const;
    [[nodiscard]] Action ButtonHitTest(float x, float y) const;
    [[nodiscard]] D2D1_POINT_2F ClientToDip(LPARAM lparam) const;
    [[nodiscard]] float DipScale() const;
    [[nodiscard]] D2D1_RECT_F ListViewport() const;
    [[nodiscard]] D2D1_RECT_F DetailViewport() const;
    [[nodiscard]] D2D1_RECT_F SliderHitRect() const;
    [[nodiscard]] int SliderValueAt(float x) const;
    [[nodiscard]] bool PointInScrollbar(D2D1_RECT_F viewport, float x, float y) const;
    void UpdateScrollbarDrag(D2D1_POINT_2F point);
    void UpdateSliderDrag(D2D1_POINT_2F point);

    HINSTANCE instance_ = nullptr;
    HWND window_ = nullptr;
    bool initialized_ = false;
    bool active_ = true;
    bool exiting_ = false;
    bool screenshot_pending_ = false;

    ui::Renderer renderer_;
    ui::Theme theme_;
    ui::TitleBar title_bar_;
    Dialog dialog_;
    core::Settings settings_;
    std::wstring settings_path_;
    StartupOptions options_;
    std::optional<core::ThemeMode> theme_override_;
    std::optional<core::Language> language_override_;

    // Library state.
    core::FontLibrary library_;
    core::FontLoader font_loader_;
    Microsoft::WRL::ComPtr<IDWriteFontCollection> loose_collection_;
    std::uint64_t scan_generation_ = 0;
    bool library_loaded_ = false;
    bool scanning_ = false;
    std::set<std::wstring> favorites_;
    Filter filter_ = Filter::All;
    std::wstring search_query_;
    std::vector<int> visible_;
    int selected_visible_ = -1;
    std::wstring selected_key_;
    int variant_index_ = 0;
    std::wstring default_status_;
    std::wstring status_message_;
    DWORD status_started_ = 0;

    // Font operation worker.
    bool action_busy_ = false;
    bool action_uninstall_ = false;
    std::wstring action_family_name_;
    bool action_succeeded_ = false;
    std::wstring action_error_;
    std::mutex action_mutex_;
    std::thread action_thread_;

    // Focus, hover and pointer state.
    FocusArea focus_ = FocusArea::List;
    HWND search_edit_ = nullptr;
    HFONT search_edit_font_ = nullptr;
    HBRUSH search_edit_brush_ = nullptr;
    UINT search_edit_dpi_ = 0;
    bool search_edit_suppress_ = false;
    int hovered_sidebar_ = -1;
    int pressed_sidebar_ = -1;
    int hovered_row_ = -1;
    int hovered_chip_ = -1;
    Action hovered_action_ = Action::None;
    Action pressed_action_ = Action::None;
    bool hovered_specimen_ = false;
    bool hovered_header_star_ = false;
    bool hovered_search_clear_ = false;
    bool pressed_search_clear_ = false;
    bool hovered_list_scrollbar_ = false;
    bool hovered_detail_scrollbar_ = false;
    bool slider_hovered_ = false;
    DragKind drag_ = DragKind::None;
    float drag_start_y_ = 0.0f;
    int drag_start_scroll_ = 0;
    bool mouse_tracking_ = false;

    // Scrolling.
    int list_scroll_ = 0;
    int detail_scroll_ = 0;
    int detail_content_height_ = 0;

    // Layout (window coordinates unless noted).
    D2D1_RECT_F title_rect_{};
    D2D1_RECT_F sidebar_rect_{};
    D2D1_RECT_F toolbar_rect_{};
    D2D1_RECT_F list_rect_{};
    D2D1_RECT_F detail_rect_{};
    D2D1_RECT_F action_bar_rect_{};
    D2D1_RECT_F status_rect_{};
    D2D1_RECT_F search_rect_{};
    D2D1_RECT_F search_clear_rect_{};
    D2D1_RECT_F sample_button_rect_{};
    D2D1_RECT_F settings_button_rect_{};
    std::vector<SidebarItem> sidebar_items_;
    std::vector<SidebarSection> sidebar_sections_;

    // Detail layout (content coordinates: y = 0 at the top of the scrollable area).
    D2D1_RECT_F header_rect_{};
    D2D1_RECT_F subtitle_rect_{};
    D2D1_RECT_F header_star_rect_{};
    D2D1_RECT_F specimen_rect_{};
    D2D1_RECT_F specimen_icon_rect_{};
    D2D1_RECT_F size_caption_rect_{};
    D2D1_RECT_F size_value_rect_{};
    D2D1_RECT_F size_track_rect_{};
    D2D1_RECT_F size_hit_rect_{};
    D2D1_RECT_F styles_label_rect_{};
    D2D1_RECT_F axes_label_rect_{};
    D2D1_RECT_F about_label_rect_{};
    std::vector<ChipLayout> chip_layouts_;
    std::vector<AxisRow> axis_rows_;
    std::vector<TextRow> text_rows_;

    // Docked action bar (window coordinates).
    D2D1_RECT_F install_button_rect_{};
    D2D1_RECT_F install_icon_rect_{};
    D2D1_RECT_F copy_button_rect_{};
    D2D1_RECT_F copy_icon_rect_{};
    D2D1_RECT_F favorite_button_rect_{};
    D2D1_RECT_F reveal_button_rect_{};
    bool show_install_button_ = false;
    bool show_uninstall_button_ = false;
    bool show_system_label_ = false;
};

} // namespace ut::app
