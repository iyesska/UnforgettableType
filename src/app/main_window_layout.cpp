#include "app/main_window_internal.h"

#include "core/fonts/font_files.h"
#include "core/text/utf8.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace ut::app {

using namespace detail;

void MainWindow::Layout() {
    if (!initialized_) {
        return;
    }
    const float width = renderer_.width();
    const float height = renderer_.height();

    title_rect_ = D2D1::RectF(0.0f, 0.0f, width, ui::kTitleBarHeight);
    title_bar_.Layout(title_rect_);

    const float status_top = std::max(ui::kTitleBarHeight, height - ui::kStatusBarHeight);
    status_rect_ = D2D1::RectF(0.0f, status_top, width, height);

    const float body_top = ui::kTitleBarHeight;
    const float body_bottom = status_rect_.top;
    const float sidebar_width = std::min(ui::kSidebarWidth, width * 0.4f);
    sidebar_rect_ = D2D1::RectF(0.0f, body_top, sidebar_width, body_bottom);

    const float right_left = sidebar_width;
    const float right_width = std::max(1.0f, width - right_left);
    action_bar_rect_ = D2D1::RectF(right_left, std::max(body_top, body_bottom - ui::kActionBarHeight),
                                   width, body_bottom);
    toolbar_rect_ = D2D1::RectF(right_left, body_top, width, body_top + ui::kToolbarHeight);

    const float lower_top = toolbar_rect_.bottom;
    const float lower_bottom = action_bar_rect_.top;
    float list_width = std::clamp(right_width * 0.35f, ui::kListMinWidth, ui::kListMaxWidth);
    list_width = std::min(list_width, std::max(220.0f, right_width - 320.0f));
    list_rect_ = D2D1::RectF(right_left, lower_top, right_left + list_width, lower_bottom);
    detail_rect_ = D2D1::RectF(list_rect_.right, lower_top, width, lower_bottom);

    // Toolbar controls.
    const float toolbar_center_y = (toolbar_rect_.top + toolbar_rect_.bottom) * 0.5f;
    const float settings_size = 30.0f;
    settings_button_rect_ =
        D2D1::RectF(width - ui::kSidePadding - settings_size, toolbar_center_y - settings_size * 0.5f,
                    width - ui::kSidePadding, toolbar_center_y + settings_size * 0.5f);
    const std::wstring sample_label = core::tr(L"Sample text");
    const float sample_width =
        std::max(96.0f, 12.0f + 14.0f + 6.0f +
                            renderer_.measure_text(sample_label, 12.0f, DWRITE_FONT_WEIGHT_MEDIUM) +
                            12.0f);
    const float sample_right = settings_button_rect_.left - 8.0f;
    sample_button_rect_ = D2D1::RectF(sample_right - sample_width, toolbar_center_y - 15.0f,
                                      sample_right, toolbar_center_y + 15.0f);
    const float search_left = toolbar_rect_.left + ui::kSidePadding;
    const float search_top = toolbar_center_y - ui::kFieldHeight * 0.5f;
    search_rect_ = D2D1::RectF(search_left, search_top,
                               std::max(search_left + 120.0f, sample_button_rect_.left - 12.0f),
                               search_top + ui::kFieldHeight);
    search_clear_rect_ = D2D1::RectF(search_rect_.right - 5.0f - 22.0f,
                                     toolbar_center_y - 11.0f, search_rect_.right - 5.0f,
                                     toolbar_center_y + 11.0f);

    // Sidebar.
    sidebar_items_.clear();
    sidebar_sections_.clear();
    const float item_left = ui::kSidebarPadding;
    const float item_right = sidebar_width - ui::kSidebarPadding;
    float y = sidebar_rect_.top + 14.0f;
    sidebar_sections_.push_back(
        SidebarSection{ core::tr(L"LIBRARY"), D2D1::RectF(16.0f, y, item_right, y + 16.0f) });
    y += 22.0f;
    for (int filter = 0; filter < 4; ++filter) {
        sidebar_items_.push_back(SidebarItem{ false, filter,
                                              D2D1::RectF(item_left, y, item_right, y + 34.0f) });
        y += 36.0f;
    }
    y += 16.0f;
    sidebar_sections_.push_back(
        SidebarSection{ core::tr(L"ACTIONS"), D2D1::RectF(16.0f, y, item_right, y + 16.0f) });
    y += 22.0f;
    const Action actions[] = { Action::AddFonts, Action::AddFolder, Action::Refresh };
    for (const Action action : actions) {
        sidebar_items_.push_back(
            SidebarItem{ true, static_cast<int>(action),
                         D2D1::RectF(item_left, y, item_right, y + 34.0f) });
        y += 36.0f;
    }

    list_scroll_ = std::clamp(list_scroll_, 0, MaxListScroll());
    BuildDetailLayout();
    PositionSearchEdit();
    UpdateSearchEditVisibility();
    InvalidateAll();
}

void MainWindow::BuildDetailLayout() {
    header_rect_ = {};
    subtitle_rect_ = {};
    header_star_rect_ = {};
    specimen_rect_ = {};
    specimen_icon_rect_ = {};
    size_caption_rect_ = {};
    size_value_rect_ = {};
    size_track_rect_ = {};
    size_hit_rect_ = {};
    styles_label_rect_ = {};
    axes_label_rect_ = {};
    about_label_rect_ = {};
    chip_layouts_.clear();
    axis_rows_.clear();
    text_rows_.clear();

    const core::FontFamily* family = CurrentFamily();
    if (family == nullptr) {
        detail_content_height_ = 0;
        detail_scroll_ = 0;
        LayoutActionBar();
        return;
    }
    const core::FontVariant* variant = CurrentVariant();
    const float content_width = std::max(
        160.0f, ui::rect_width(detail_rect_) - 2.0f * ui::kDetailPadding -
                    ui::kDetailScrollPadding);
    const auto row = [](float x, float top, float width, float height) {
        return D2D1::RectF(x, top, x + width, top + height);
    };

    float y = 20.0f;
    header_rect_ = row(0.0f, y, content_width - 42.0f, 32.0f);
    subtitle_rect_ = row(0.0f, y + 34.0f, content_width - 42.0f, 18.0f);
    header_star_rect_ = D2D1::RectF(content_width - 32.0f, y, content_width, y + 32.0f);
    y += 34.0f + 18.0f + 14.0f;

    // Specimen card.
    const std::wstring sample =
        settings_.preview_text.empty() ? std::wstring(core::kDefaultPreviewText)
                                       : settings_.preview_text;
    const float specimen_size = static_cast<float>(settings_.specimen_size);
    IDWriteFontCollection* collection = CollectionFor(family->source);
    float text_height = 0.0f;
    if (variant != nullptr && collection != nullptr) {
        const ui::SpecimenStyle style = SpecimenStyleFor(*family, *variant, collection);
        text_height = renderer_.measure_specimen_height(sample, content_width - 40.0f,
                                                        specimen_size, style);
    }
    if (text_height < specimen_size * 1.15f) {
        text_height = specimen_size * 1.15f;
    }
    const float card_height =
        std::max(ui::kSpecimenMinHeight, 42.0f + text_height + ui::kDetailBottomPadding);
    specimen_rect_ = row(0.0f, y, content_width, card_height);
    specimen_icon_rect_ =
        D2D1::RectF(content_width - 20.0f - 28.0f, y + 12.0f, content_width - 20.0f, y + 40.0f);
    y = specimen_rect_.bottom + 20.0f;

    // Size slider.
    size_caption_rect_ = row(0.0f, y, 120.0f, 16.0f);
    size_value_rect_ = D2D1::RectF(std::max(120.0f, content_width - 140.0f), y, content_width,
                                   y + 16.0f);
    size_track_rect_ = D2D1::RectF(0.0f, y + 28.0f, content_width, y + 36.0f);
    size_hit_rect_ = D2D1::RectF(0.0f, y + 16.0f, content_width, y + 48.0f);
    y += 48.0f;

    // Style chips.
    styles_label_rect_ = row(0.0f, y, content_width, 16.0f);
    y += 24.0f;
    float chip_x = 0.0f;
    const int variant_count = static_cast<int>(family->variants.size());
    for (int index = 0; index < variant_count; ++index) {
        const std::wstring label = variant_label(family->variants[static_cast<std::size_t>(index)],
                                                 *family);
        const float chip_width = std::max(
            48.0f, renderer_.measure_text(label, 12.0f, DWRITE_FONT_WEIGHT_MEDIUM) + 24.0f);
        if (chip_x > 0.0f && chip_x + chip_width > content_width) {
            chip_x = 0.0f;
            y += ui::kChipHeight + ui::kChipGap;
        }
        chip_layouts_.push_back(
            ChipLayout{ index, D2D1::RectF(chip_x, y, chip_x + chip_width, y + ui::kChipHeight) });
        chip_x += chip_width + ui::kChipGap;
    }
    if (variant_count > 0) {
        y += ui::kChipHeight + 20.0f;
    }

    // Variable axes.
    if (variant != nullptr && !variant->axes.empty()) {
        axes_label_rect_ = row(0.0f, y, content_width, 16.0f);
        y += 24.0f;
        for (const core::FontAxis& axis : variant->axes) {
            std::wstring text = axis.name;
            if (!axis.tag.empty()) {
                text += L" (" + axis.tag + L")";
            }
            text += L"  \u00B7  " + axis_number(axis.min_value) + L"\u2013" +
                    axis_number(axis.max_value) + L"  \u00B7  " + core::tr(L"Default") + L" " +
                    axis_number(axis.default_value);
            axis_rows_.push_back(AxisRow{ std::move(text), row(0.0f, y, content_width, 22.0f) });
            y += 22.0f;
        }
        y += 12.0f;
    }

    // About metadata.
    about_label_rect_ = row(0.0f, y, content_width, 16.0f);
    y += 26.0f;
    const float value_x = ui::kAboutKeyWidth + 16.0f;
    const float value_width = std::max(80.0f, content_width - value_x);
    const auto add_row = [&](const std::wstring& key, const std::wstring& raw_value) {
        const std::wstring value = core::trim(raw_value);
        if (value.empty()) {
            return;
        }
        const float height =
            std::max(20.0f, renderer_.measure_wrapped_text_height(value, value_width, 12.0f,
                                                                  DWRITE_FONT_WEIGHT_MEDIUM));
        TextRow text_row;
        text_row.key = key;
        text_row.value = value;
        text_row.key_rect = row(0.0f, y, ui::kAboutKeyWidth, 20.0f);
        text_row.value_rect = row(value_x, y, value_width, height);
        text_rows_.push_back(std::move(text_row));
        y += height + 10.0f;
    };

    add_row(core::tr(L"Source"), source_label(*family));
    add_row(core::tr(L"Foundry"), family->foundry);
    add_row(core::tr(L"Designer"), family->designer);
    add_row(core::tr(L"Version"), family->version);
    add_row(core::tr(L"License"), family->license);
    std::wstring file_path = variant != nullptr ? variant->file_path : std::wstring();
    if (file_path.empty()) {
        for (const core::FontVariant& candidate : family->variants) {
            if (!candidate.file_path.empty()) {
                file_path = candidate.file_path;
                break;
            }
        }
    }
    add_row(core::tr(L"File"), file_path);

    detail_content_height_ =
        static_cast<int>(std::ceil(y + ui::kDetailBottomPadding - 10.0f));
    detail_scroll_ = std::clamp(detail_scroll_, 0, MaxDetailScroll());
    LayoutActionBar();
}

void MainWindow::LayoutActionBar() {
    install_button_rect_ = {};
    install_icon_rect_ = {};
    copy_button_rect_ = {};
    copy_icon_rect_ = {};
    reveal_button_rect_ = {};
    favorite_button_rect_ = {};
    show_install_button_ = false;
    show_uninstall_button_ = false;
    show_system_label_ = false;

    const core::FontFamily* family = CurrentFamily();
    if (family == nullptr || ui::rect_width(action_bar_rect_) <= 0.0f) {
        return;
    }

    const float top = action_bar_rect_.top + (ui::kActionBarHeight - ui::kButtonHeight) * 0.5f;
    const float bottom = top + ui::kButtonHeight;
    float right = action_bar_rect_.right - ui::kSidePadding;

    favorite_button_rect_ = D2D1::RectF(right - 30.0f, top, right, bottom);
    right -= 30.0f + 8.0f;

    bool has_file = false;
    for (const core::FontVariant& candidate : family->variants) {
        if (!candidate.file_path.empty()) {
            has_file = true;
            break;
        }
    }
    if (has_file) {
        const std::wstring reveal_label = core::tr(L"Reveal in Explorer");
        const float reveal_width =
            action_button_width(renderer_, reveal_label, DWRITE_FONT_WEIGHT_MEDIUM);
        reveal_button_rect_ = D2D1::RectF(right - reveal_width, top, right, bottom);
        right -= reveal_width + 8.0f;
    }

    const std::wstring copy_label = core::tr(L"Copy CSS");
    const float copy_width = action_button_width(renderer_, copy_label, DWRITE_FONT_WEIGHT_MEDIUM);
    copy_button_rect_ = D2D1::RectF(right - copy_width, top, right, bottom);
    copy_icon_rect_ = D2D1::RectF(copy_button_rect_.left + 12.0f, top + 8.0f,
                                  copy_button_rect_.left + 26.0f, top + 22.0f);
    right -= copy_width + 8.0f;

    show_install_button_ = family->source == core::FontSource::File;
    show_uninstall_button_ = family->source == core::FontSource::System && family->per_user;
    show_system_label_ = family->source == core::FontSource::System && !family->per_user;

    if (show_install_button_ || show_uninstall_button_) {
        const std::wstring label = show_install_button_ ? core::tr(L"Install")
                                                        : core::tr(L"Uninstall");
        const float width = action_button_width(renderer_, label, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        install_button_rect_ = D2D1::RectF(right - width, top, right, bottom);
        install_icon_rect_ = D2D1::RectF(install_button_rect_.left + 12.0f, top + 8.0f,
                                         install_button_rect_.left + 26.0f, top + 22.0f);
    }
}

D2D1_RECT_F MainWindow::DetailToWindow(D2D1_RECT_F content_rect) const {
    return ui::translated(content_rect, detail_rect_.left + ui::kDetailPadding,
                          detail_rect_.top - static_cast<float>(detail_scroll_));
}

D2D1_RECT_F MainWindow::RowRect(int visible_index) const {
    const float top = list_rect_.top + ui::kListTopPadding +
                      static_cast<float>(visible_index) * (ui::kListRowHeight + ui::kListRowGap) -
                      static_cast<float>(list_scroll_);
    return D2D1::RectF(list_rect_.left + ui::kListSidePadding, top,
                       list_rect_.right - ui::kListSidePadding, top + ui::kListRowHeight);
}

int MainWindow::ListContentHeight() const {
    const int count = static_cast<int>(visible_.size());
    if (count == 0) {
        return 0;
    }
    const float height = ui::kListTopPadding +
                         static_cast<float>(count) * ui::kListRowHeight +
                         static_cast<float>(count - 1) * ui::kListRowGap +
                         ui::kListBottomPadding;
    return static_cast<int>(std::lround(height));
}

int MainWindow::MaxListScroll() const {
    return std::max(0, ListContentHeight() -
                           static_cast<int>(std::lround(ui::rect_height(list_rect_))));
}

int MainWindow::MaxDetailScroll() const {
    return std::max(0, detail_content_height_ -
                           static_cast<int>(std::lround(ui::rect_height(detail_rect_))));
}

D2D1_RECT_F MainWindow::ListViewport() const {
    return list_rect_;
}

D2D1_RECT_F MainWindow::DetailViewport() const {
    return detail_rect_;
}

D2D1_RECT_F MainWindow::SliderHitRect() const {
    if (CurrentFamily() == nullptr) {
        return {};
    }
    return DetailToWindow(size_hit_rect_);
}

int MainWindow::SliderValueAt(float x) const {
    if (size_track_rect_.right <= size_track_rect_.left) {
        return settings_.specimen_size;
    }
    const float base_x = detail_rect_.left + ui::kDetailPadding;
    const float inset = ui::kSliderThumb + 2.0f;
    const float left = base_x + size_track_rect_.left + inset;
    const float right = base_x + size_track_rect_.right - inset;
    const float t = std::clamp((x - left) / std::max(1.0f, right - left), 0.0f, 1.0f);
    const int value = static_cast<int>(std::lround(
        static_cast<float>(core::kMinSpecimenSize) +
        t * static_cast<float>(core::kMaxSpecimenSize - core::kMinSpecimenSize)));
    return std::clamp(value, core::kMinSpecimenSize, core::kMaxSpecimenSize);
}

int MainWindow::SidebarHitTest(float x, float y) const {
    for (std::size_t index = 0; index < sidebar_items_.size(); ++index) {
        if (ui::contains(sidebar_items_[index].rect, x, y)) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

int MainWindow::RowHitTest(float x, float y) const {
    if (visible_.empty() || !ui::contains(list_rect_, x, y)) {
        return -1;
    }
    for (std::size_t index = 0; index < visible_.size(); ++index) {
        if (ui::contains(RowRect(static_cast<int>(index)), x, y)) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

int MainWindow::ChipHitTest(float x, float y) const {
    if (CurrentFamily() == nullptr || !ui::contains(detail_rect_, x, y)) {
        return -1;
    }
    const float cx = x - detail_rect_.left - ui::kDetailPadding;
    const float cy = y - detail_rect_.top + static_cast<float>(detail_scroll_);
    for (const ChipLayout& chip : chip_layouts_) {
        if (ui::contains(chip.rect, cx, cy)) {
            return chip.variant_index;
        }
    }
    return -1;
}

MainWindow::Action MainWindow::ButtonHitTest(float x, float y) const {
    const auto hit = [&](const D2D1_RECT_F& rect) {
        return ui::rect_width(rect) > 0.0f && ui::contains(rect, x, y);
    };
    if ((show_install_button_ || show_uninstall_button_) && hit(install_button_rect_)) {
        return Action::Install;
    }
    if (hit(copy_button_rect_)) {
        return Action::CopyCss;
    }
    if (hit(reveal_button_rect_)) {
        return Action::Reveal;
    }
    if (hit(favorite_button_rect_)) {
        return Action::Favorite;
    }
    return Action::None;
}

D2D1_POINT_2F MainWindow::ClientToDip(LPARAM lparam) const {
    const float scale = DipScale();
    return D2D1::Point2F(static_cast<float>(static_cast<short>(LOWORD(lparam))) / scale,
                         static_cast<float>(static_cast<short>(HIWORD(lparam))) / scale);
}

float MainWindow::DipScale() const {
    const UINT dpi = window_ != nullptr ? GetDpiForWindow(window_) : 0;
    return dpi > 0 ? static_cast<float>(dpi) / 96.0f : 1.0f;
}

bool MainWindow::PointInScrollbar(D2D1_RECT_F viewport, float x, float y) const {
    return x >= viewport.right - ui::kScrollbarHitWidth && x <= viewport.right + 1.0f &&
           y >= viewport.top && y <= viewport.bottom;
}

void MainWindow::UpdateScrollbarDrag(D2D1_POINT_2F point) {
    const bool is_list = drag_ == DragKind::ListScroll;
    if (!is_list && drag_ != DragKind::DetailScroll) {
        return;
    }
    const D2D1_RECT_F viewport = is_list ? list_rect_ : detail_rect_;
    const float content_height =
        is_list ? static_cast<float>(ListContentHeight())
                : static_cast<float>(detail_content_height_);
    const int max_scroll = is_list ? MaxListScroll() : MaxDetailScroll();
    if (max_scroll <= 0) {
        return;
    }
    const int current = is_list ? list_scroll_ : detail_scroll_;
    const ScrollMetrics metrics = scroll_metrics(viewport, content_height, current);
    if (!metrics.active) {
        return;
    }
    const float travel = std::max(1.0f, metrics.track_height - metrics.thumb_height);
    const float delta =
        (point.y - drag_start_y_) * metrics.max_scroll / travel;
    const int next = std::clamp(
        drag_start_scroll_ + static_cast<int>(std::lround(delta)), 0, max_scroll);
    if (is_list) {
        if (next != list_scroll_) {
            list_scroll_ = next;
            InvalidateAll();
        }
    } else if (next != detail_scroll_) {
        detail_scroll_ = next;
        InvalidateAll();
    }
}

void MainWindow::UpdateSliderDrag(D2D1_POINT_2F point) {
    if (drag_ != DragKind::Slider) {
        return;
    }
    SetSpecimenSize(SliderValueAt(point.x));
}

} // namespace ut::app
