#include "app/main_window_internal.h"

#include "core/fonts/font_files.h"
#include "core/text/format.h"
#include "core/text/localization.h"
#include "core/text/utf8.h"
#include "ui/rendering/icons.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace ut::app {

using namespace detail;
using ui::Icon;

namespace {

constexpr float kSidebarIconSize = 15.0f;
constexpr float kSidebarIconInset = 10.0f;
constexpr float kSidebarLabelInset = 34.0f;
constexpr float kSidebarCountReserve = 44.0f;
constexpr float kFocusRingWidth = 1.5f;
constexpr float kFocusRingOffset = 2.0f;

Icon sidebar_filter_icon(int filter) {
    switch (filter) {
    case 0:
        return Icon::Type;
    case 1:
        return Icon::Check;
    case 2:
        return Icon::Folder;
    case 3:
    default:
        return Icon::Star;
    }
}

std::wstring sidebar_filter_label(int filter) {
    switch (filter) {
    case 0:
        return core::tr(L"All fonts");
    case 1:
        return core::tr(L"Installed");
    case 2:
        return core::tr(L"Font files");
    case 3:
    default:
        return core::tr(L"Favorites");
    }
}

void draw_empty_state(ui::Renderer& renderer, const ui::Theme& theme, D2D1_RECT_F area,
                      Icon icon, const std::wstring& title, const std::wstring& body) {
    const float center_x = (area.left + area.right) * 0.5f;
    const float center_y = (area.top + area.bottom) * 0.5f;
    const float body_width =
        std::min(380.0f, std::max(120.0f, ui::rect_width(area) - 56.0f));
    const float body_height =
        std::max(20.0f, renderer.measure_wrapped_text_height(body, body_width, 11.5f,
                                                             DWRITE_FONT_WEIGHT_REGULAR));
    const float total = 36.0f + 14.0f + 22.0f + 8.0f + body_height;
    float y = std::max(area.top + 16.0f, center_y - total * 0.5f);
    const D2D1_RECT_F icon_rect =
        D2D1::RectF(center_x - 18.0f, y, center_x + 18.0f, y + 36.0f);
    ui::draw_icon(renderer, icon, icon_rect, theme.text_muted, 1.35f);
    y += 36.0f + 14.0f;
    renderer.draw_text(title, D2D1::RectF(area.left + 20.0f, y, area.right - 20.0f, y + 22.0f),
                       14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme.text,
                       DWRITE_TEXT_ALIGNMENT_CENTER);
    y += 22.0f + 8.0f;
    renderer.draw_text(body,
                       D2D1::RectF(center_x - body_width * 0.5f, y, center_x + body_width * 0.5f,
                                   y + body_height),
                       11.5f, DWRITE_FONT_WEIGHT_REGULAR, theme.text_muted,
                       DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
}

} // namespace

void MainWindow::InvalidateAll() {
    if (window_ != nullptr) {
        InvalidateRect(window_, nullptr, FALSE);
    }
}

void MainWindow::Paint() {
    if (!renderer_.Begin(theme_.window)) {
        return;
    }
    ID2D1HwndRenderTarget* target = renderer_.target();
    if (target == nullptr) {
        renderer_.End();
        return;
    }
    PaintSidebar();
    PaintToolbar();
    PaintList();
    PaintDetail();
    PaintActionBar();
    PaintStatusBar();
    title_bar_.Paint(renderer_, theme_, IsZoomed(window_) != FALSE, active_);
    renderer_.End();
}

void MainWindow::PaintSidebar() {
    ID2D1HwndRenderTarget* target = renderer_.target();
    if (target == nullptr) {
        return;
    }
    if (ID2D1SolidColorBrush* fill = renderer_.brush(theme_.window)) {
        target->FillRectangle(sidebar_rect_, fill);
    }
    if (ID2D1SolidColorBrush* border = renderer_.brush(theme_.border)) {
        const float line_x = sidebar_rect_.right - 0.5f;
        target->DrawLine(D2D1::Point2F(line_x, sidebar_rect_.top),
                         D2D1::Point2F(line_x, sidebar_rect_.bottom), border, 1.0f);
    }

    for (const SidebarSection& section : sidebar_sections_) {
        renderer_.draw_tracked_text(section.label, section.rect, 9.5f,
                                    DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text_muted, 1.4f);
    }

    int installed_count = 0;
    int file_count = 0;
    int favorite_count = 0;
    for (const core::FontFamily& family : library_.families) {
        if (family.source == core::FontSource::System) {
            ++installed_count;
        } else {
            ++file_count;
        }
        if (IsFavorite(family)) {
            ++favorite_count;
        }
    }
    const int filter_counts[4] = { static_cast<int>(library_.families.size()), installed_count,
                                   file_count, favorite_count };

    for (std::size_t index = 0; index < sidebar_items_.size(); ++index) {
        const SidebarItem& item = sidebar_items_[index];
        const bool active = !item.action && item.index == static_cast<int>(filter_);
        const bool hovered = hovered_sidebar_ == static_cast<int>(index);
        const bool pressed = pressed_sidebar_ == static_cast<int>(index);
        const D2D1_RECT_F rect = item.rect;

        D2D1_COLOR_F fill_color{};
        bool has_fill = false;
        if (active) {
            fill_color = theme_.selection;
            has_fill = true;
        } else if (pressed) {
            fill_color = theme_.active;
            has_fill = true;
        } else if (hovered) {
            fill_color = theme_.hover;
            has_fill = true;
        }
        if (has_fill) {
            if (ID2D1SolidColorBrush* brush = renderer_.brush(fill_color)) {
                target->FillRoundedRectangle(
                    D2D1::RoundedRect(rect, ui::kSidebarItemRadius, ui::kSidebarItemRadius), brush);
            }
        }

        const float center_y = (rect.top + rect.bottom) * 0.5f;
        Icon icon = Icon::None;
        std::wstring label;
        if (item.action) {
            const Action action = static_cast<Action>(item.index);
            switch (action) {
            case Action::AddFonts:
                icon = Icon::Plus;
                label = core::tr(L"Add fonts\u2026");
                break;
            case Action::AddFolder:
                icon = Icon::Folder;
                label = core::tr(L"Add folder\u2026");
                break;
            case Action::Refresh:
            default:
                icon = Icon::Refresh;
                label = core::tr(L"Refresh");
                break;
            }
        } else {
            icon = sidebar_filter_icon(item.index);
            label = sidebar_filter_label(item.index);
        }

        const D2D1_COLOR_F icon_color =
            active ? theme_.accent : (hovered ? theme_.text_secondary : theme_.text_muted);
        const D2D1_RECT_F icon_rect =
            D2D1::RectF(rect.left + kSidebarIconInset, center_y - kSidebarIconSize * 0.5f,
                        rect.left + kSidebarIconInset + kSidebarIconSize,
                        center_y + kSidebarIconSize * 0.5f);
        ui::draw_icon(renderer_, icon, icon_rect, icon_color, 1.3f);

        const float label_right =
            item.action ? rect.right - 10.0f : rect.right - kSidebarCountReserve;
        renderer_.draw_text(label,
                            D2D1::RectF(rect.left + kSidebarLabelInset, rect.top, label_right,
                                        rect.bottom),
                            12.0f, DWRITE_FONT_WEIGHT_MEDIUM,
                            active ? theme_.selection_text
                                   : (hovered ? theme_.text : theme_.text_secondary));
        if (!item.action) {
            renderer_.draw_text(
                core::format_uint(static_cast<std::uint64_t>(filter_counts[item.index])),
                D2D1::RectF(rect.right - kSidebarCountReserve, rect.top, rect.right - 10.0f,
                            rect.bottom),
                10.5f, DWRITE_FONT_WEIGHT_MEDIUM,
                active ? theme_.selection_text_secondary : theme_.text_muted,
                DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
    }
}

void MainWindow::PaintToolbar() {
    ID2D1HwndRenderTarget* target = renderer_.target();
    if (target == nullptr) {
        return;
    }
    if (ID2D1SolidColorBrush* fill = renderer_.brush(theme_.chrome)) {
        target->FillRectangle(toolbar_rect_, fill);
    }
    if (ID2D1SolidColorBrush* border = renderer_.brush(theme_.border)) {
        target->DrawLine(D2D1::Point2F(toolbar_rect_.left, toolbar_rect_.bottom - 0.5f),
                         D2D1::Point2F(toolbar_rect_.right, toolbar_rect_.bottom - 0.5f), border,
                         1.0f);
    }

    // Search field.
    const D2D1_RECT_F search = search_rect_;
    const bool search_focused = focus_ == FocusArea::Search;
    if (ID2D1SolidColorBrush* fill = renderer_.brush(theme_.content)) {
        target->FillRoundedRectangle(
            D2D1::RoundedRect(search, ui::kFieldRadius, ui::kFieldRadius), fill);
    }
    if (ID2D1SolidColorBrush* border =
            renderer_.brush(search_focused ? theme_.accent : theme_.border)) {
        target->DrawRoundedRectangle(
            D2D1::RoundedRect(ui::inset(search, 0.75f), ui::kFieldRadius, ui::kFieldRadius), border,
            search_focused ? 1.5f : 1.0f);
    }
    const float search_center_y = (search.top + search.bottom) * 0.5f;
    ui::draw_icon(renderer_, Icon::Search,
                  D2D1::RectF(search.left + 10.0f, search_center_y - 7.0f, search.left + 24.0f,
                              search_center_y + 7.0f),
                  search_focused ? theme_.text_secondary : theme_.text_muted, 1.3f);

    const bool has_query = !search_query_.empty();
    const D2D1_RECT_F text_rect = search_text_rect(search, has_query);
    const float available = ui::rect_width(text_rect);
    const float offset =
        search_focused
            ? search_scroll_offset(renderer_, search_query_, search_caret_, available)
            : 0.0f;
    renderer_.push_clip(text_rect);
    if (!has_query) {
        renderer_.draw_text(core::tr(L"Search fonts"), text_rect, 12.5f,
                            DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_muted);
    } else {
        const float text_width =
            renderer_.measure_text(search_query_, 12.5f, DWRITE_FONT_WEIGHT_MEDIUM) + 24.0f;
        const D2D1_RECT_F shifted =
            D2D1::RectF(text_rect.left - offset, text_rect.top,
                        text_rect.left - offset + std::max(available, text_width), text_rect.bottom);
        renderer_.draw_text(search_query_, shifted, 12.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text);
    }
    if (search_focused && caret_visible_) {
        const float caret_x =
            text_rect.left + search_caret_pixel(renderer_, search_query_, search_caret_) - offset;
        const float clamped_x =
            std::clamp(caret_x, text_rect.left, std::max(text_rect.left, text_rect.right - 1.0f));
        if (ID2D1SolidColorBrush* caret = renderer_.brush(theme_.accent)) {
            target->DrawLine(D2D1::Point2F(clamped_x, search.top + 8.0f),
                             D2D1::Point2F(clamped_x, search.bottom - 8.0f), caret, 1.2f);
        }
    }
    renderer_.pop_clip();

    if (has_query && ui::rect_width(search_clear_rect_) > 0.0f) {
        const D2D1_RECT_F clear = search_clear_rect_;
        const bool hovered = hovered_search_clear_;
        if (hovered || pressed_search_clear_) {
            if (ID2D1SolidColorBrush* fill = renderer_.brush(pressed_search_clear_ ? theme_.active
                                                                                    : theme_.hover)) {
                const float cx = (clear.left + clear.right) * 0.5f;
                const float cy = (clear.top + clear.bottom) * 0.5f;
                target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 11.0f, 11.0f), fill);
            }
        }
        const float cx = (clear.left + clear.right) * 0.5f;
        const float cy = (clear.top + clear.bottom) * 0.5f;
        ui::draw_icon(renderer_, Icon::Close,
                      D2D1::RectF(cx - 5.0f, cy - 5.0f, cx + 5.0f, cy + 5.0f),
                      hovered ? theme_.text : theme_.text_muted, 1.35f);
    }

    // Sample text button.
    {
        const D2D1_RECT_F rect = sample_button_rect_;
        const bool hovered = hovered_action_ == Action::SampleText;
        const bool pressed = pressed_action_ == Action::SampleText;
        D2D1_COLOR_F fill_color = theme_.content;
        if (pressed) {
            fill_color = theme_.active;
        } else if (hovered) {
            fill_color = theme_.hover;
        }
        if (ID2D1SolidColorBrush* fill = renderer_.brush(fill_color)) {
            target->FillRoundedRectangle(D2D1::RoundedRect(rect, ui::kButtonRadius, ui::kButtonRadius),
                                         fill);
        }
        if (ID2D1SolidColorBrush* border = renderer_.brush(theme_.border)) {
            target->DrawRoundedRectangle(
                D2D1::RoundedRect(ui::inset(rect, 0.5f), ui::kButtonRadius, ui::kButtonRadius),
                border, 1.0f);
        }
        const float cy = (rect.top + rect.bottom) * 0.5f;
        ui::draw_icon(renderer_, Icon::Pencil,
                      D2D1::RectF(rect.left + 12.0f, cy - 7.0f, rect.left + 26.0f, cy + 7.0f),
                      hovered ? theme_.text : theme_.text_secondary, 1.3f);
        renderer_.draw_text(core::tr(L"Sample text"),
                            D2D1::RectF(rect.left + 32.0f, rect.top, rect.right - 10.0f, rect.bottom),
                            12.0f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text);
    }

    // Settings button.
    {
        const D2D1_RECT_F rect = settings_button_rect_;
        const bool hovered = hovered_action_ == Action::Settings;
        const bool pressed = pressed_action_ == Action::Settings;
        if (hovered || pressed) {
            if (ID2D1SolidColorBrush* fill = renderer_.brush(pressed ? theme_.active : theme_.hover)) {
                target->FillRoundedRectangle(
                    D2D1::RoundedRect(rect, ui::kButtonRadius, ui::kButtonRadius), fill);
            }
        }
        const float cy = (rect.top + rect.bottom) * 0.5f;
        ui::draw_icon(renderer_, Icon::Gear, D2D1::RectF(rect.left + 7.5f, cy - 7.5f, rect.left + 22.5f, cy + 7.5f),
                      hovered ? theme_.text : theme_.text_secondary, 1.3f);
    }
}

void MainWindow::PaintList() {
    ID2D1HwndRenderTarget* target = renderer_.target();
    if (target == nullptr) {
        return;
    }
    if (ID2D1SolidColorBrush* fill = renderer_.brush(theme_.window)) {
        target->FillRectangle(list_rect_, fill);
    }

    if (visible_.empty()) {
        PaintListEmptyState(list_rect_);
        return;
    }

    renderer_.push_clip(list_rect_);
    for (std::size_t position = 0; position < visible_.size(); ++position) {
        const int row_index = static_cast<int>(position);
        const D2D1_RECT_F row = RowRect(row_index);
        if (row.bottom <= list_rect_.top || row.top >= list_rect_.bottom) {
            continue;
        }
        const core::FontFamily& family =
            library_.families[static_cast<std::size_t>(visible_[position])];
        const bool selected = row_index == selected_visible_;
        const bool hovered = row_index == hovered_row_;

        if (selected) {
            if (ID2D1SolidColorBrush* fill = renderer_.brush(theme_.selection)) {
                target->FillRoundedRectangle(
                    D2D1::RoundedRect(row, ui::kListRowRadius, ui::kListRowRadius), fill);
            }
            if (ID2D1SolidColorBrush* ring = renderer_.brush(theme_.accent)) {
                target->DrawRoundedRectangle(
                    D2D1::RoundedRect(ui::inset(row, 0.75f), ui::kListRowRadius, ui::kListRowRadius),
                    ring, 1.5f);
            }
        } else if (hovered) {
            if (ID2D1SolidColorBrush* fill = renderer_.brush(theme_.hover)) {
                target->FillRoundedRectangle(
                    D2D1::RoundedRect(row, ui::kListRowRadius, ui::kListRowRadius), fill);
            }
        }

        const bool favorite = IsFavorite(family);
        const D2D1_COLOR_F primary = selected ? theme_.selection_text : theme_.text;
        const D2D1_COLOR_F secondary =
            selected ? theme_.selection_text_secondary : theme_.text_muted;
        const std::size_t variant_index =
            static_cast<std::size_t>(DefaultVariantIndex(family));
        const core::FontVariant& variant = family.variants[variant_index];
        IDWriteFontCollection* collection = CollectionFor(family.source);
        bool drawn = false;
        if (collection != nullptr) {
            const ui::SpecimenStyle style = SpecimenStyleFor(family, variant, collection);
            // Icon and symbol fonts have no glyphs for their own name; show it in the UI
            // typeface instead of a row of replacement boxes.
            if (renderer_.specimen_covers_all(family.name, style)) {
                drawn = renderer_.draw_specimen(
                    family.name,
                    D2D1::RectF(row.left + 14.0f, row.top + 6.0f,
                                row.right - (favorite ? 32.0f : 14.0f), row.top + 50.0f),
                    ui::kListSpecimenSize, style, primary, DWRITE_TEXT_ALIGNMENT_LEADING,
                    DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
            }
        }
        if (!drawn) {
            renderer_.draw_text(family.name,
                                D2D1::RectF(row.left + 14.0f, row.top + 6.0f,
                                            row.right - 14.0f, row.top + 46.0f),
                                15.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, primary);
        }
        renderer_.draw_text(family_meta(family),
                            D2D1::RectF(row.left + 14.0f, row.top + 48.0f, row.right - 14.0f,
                                        row.top + 68.0f),
                            10.5f, DWRITE_FONT_WEIGHT_MEDIUM, secondary);
        if (favorite) {
            ui::draw_icon(renderer_, Icon::StarFilled,
                          D2D1::RectF(row.right - 27.0f, row.top + 15.0f, row.right - 13.0f,
                                      row.top + 29.0f),
                          theme_.accent, 1.0f);
        }
    }
    renderer_.pop_clip();

    PaintScrollbar(list_rect_, static_cast<float>(ListContentHeight()), list_scroll_,
                   hovered_list_scrollbar_ || drag_ == DragKind::ListScroll);
}

void MainWindow::PaintListEmptyState(D2D1_RECT_F area) {
    const bool loading = scanning_ && library_.families.empty();
    if (loading) {
        draw_empty_state(renderer_, theme_, area, Icon::Type, core::tr(L"Reading fonts\u2026"),
                         core::tr(L"Windows fonts and your added files are being indexed."));
    } else if (!library_.families.empty()) {
        draw_empty_state(renderer_, theme_, area, Icon::Search, core::tr(L"No fonts found"),
                         core::tr(L"Try a different search or filter."));
    } else {
        draw_empty_state(renderer_, theme_, area, Icon::Type,
                         core::tr(L"No fonts in the library."),
                         core::tr(L"Add font files or folders to preview them without installing."));
    }
}

void MainWindow::PaintDetail() {
    ID2D1HwndRenderTarget* target = renderer_.target();
    if (target == nullptr) {
        return;
    }
    if (ID2D1SolidColorBrush* fill = renderer_.brush(theme_.content)) {
        target->FillRectangle(detail_rect_, fill);
    }
    if (ID2D1SolidColorBrush* border = renderer_.brush(theme_.border)) {
        target->DrawLine(D2D1::Point2F(detail_rect_.left - 0.5f, detail_rect_.top),
                         D2D1::Point2F(detail_rect_.left - 0.5f, detail_rect_.bottom), border, 1.0f);
    }

    if (CurrentFamily() == nullptr) {
        const bool loading = scanning_ && library_.families.empty();
        if (loading) {
            draw_empty_state(renderer_, theme_, detail_rect_, Icon::Type,
                             core::tr(L"Reading fonts\u2026"),
                             core::tr(L"Windows fonts and your added files are being indexed."));
        } else if (library_.families.empty()) {
            draw_empty_state(renderer_, theme_, detail_rect_, Icon::Type,
                             core::tr(L"No fonts in the library."),
                             core::tr(L"Add font files or folders to preview them without installing."));
        } else if (visible_.empty()) {
            draw_empty_state(renderer_, theme_, detail_rect_, Icon::Search,
                             core::tr(L"No fonts found"),
                             core::tr(L"Try a different search or filter."));
        } else {
            draw_empty_state(
                renderer_, theme_, detail_rect_, Icon::Type,
                core::tr(L"Select a font to see its specimen."),
                core::tr(L"Choose a font from the list, or add a font file to preview it without installing."));
        }
        return;
    }

    renderer_.push_clip(detail_rect_);
    PaintDetailScrollContent();
    renderer_.pop_clip();
    PaintScrollbar(detail_rect_, static_cast<float>(detail_content_height_), detail_scroll_,
                   hovered_detail_scrollbar_ || drag_ == DragKind::DetailScroll);
}

void MainWindow::PaintDetailScrollContent() {
    ID2D1HwndRenderTarget* target = renderer_.target();
    const core::FontFamily* family = CurrentFamily();
    const core::FontVariant* variant = CurrentVariant();
    if (target == nullptr || family == nullptr) {
        return;
    }

    // Header.
    renderer_.draw_text(family->name, DetailToWindow(header_rect_), 22.0f,
                        DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text);
    renderer_.draw_text(family_meta(*family), DetailToWindow(subtitle_rect_), 11.5f,
                        DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_secondary);
    {
        const D2D1_RECT_F star = DetailToWindow(header_star_rect_);
        const bool favorite = IsFavorite(*family);
        if (hovered_header_star_) {
            if (ID2D1SolidColorBrush* fill = renderer_.brush(theme_.hover)) {
                target->FillRoundedRectangle(
                    D2D1::RoundedRect(star, ui::kButtonRadius, ui::kButtonRadius), fill);
            }
        }
        ui::draw_icon(renderer_, favorite ? Icon::StarFilled : Icon::Star, ui::inset(star, 8.0f),
                      favorite ? theme_.accent : (hovered_header_star_ ? theme_.text : theme_.text_secondary),
                      1.3f);
    }

    // Specimen card.
    {
        const D2D1_RECT_F card = DetailToWindow(specimen_rect_);
        if (ID2D1SolidColorBrush* fill = renderer_.brush(theme_.raised)) {
            target->FillRoundedRectangle(D2D1::RoundedRect(card, ui::kCardRadius, ui::kCardRadius),
                                         fill);
        }
        if (ID2D1SolidColorBrush* border = renderer_.brush(theme_.border)) {
            target->DrawRoundedRectangle(
                D2D1::RoundedRect(ui::inset(card, 0.5f), ui::kCardRadius, ui::kCardRadius), border,
                1.0f);
        }
        renderer_.draw_tracked_text(
            core::tr(L"TEXT PREVIEW"),
            D2D1::RectF(card.left + 20.0f, card.top + 12.0f, card.right - 64.0f, card.top + 32.0f),
            9.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text_muted, 1.4f);

        const D2D1_RECT_F edit = DetailToWindow(specimen_icon_rect_);
        if (hovered_specimen_) {
            if (ID2D1SolidColorBrush* fill = renderer_.brush(theme_.hover)) {
                target->FillRoundedRectangle(
                    D2D1::RoundedRect(edit, ui::kButtonRadius, ui::kButtonRadius), fill);
            }
        }
        ui::draw_icon(renderer_, Icon::Pencil, ui::inset(edit, 7.0f),
                      hovered_specimen_ ? theme_.text : theme_.text_secondary, 1.3f);

        const D2D1_RECT_F text_rect =
            DetailToWindow(D2D1::RectF(specimen_rect_.left + 20.0f, specimen_rect_.top + 42.0f,
                                       specimen_rect_.right - 20.0f, specimen_rect_.bottom - 20.0f));
        const std::wstring sample =
            settings_.preview_text.empty() ? std::wstring(core::kDefaultPreviewText)
                                           : settings_.preview_text;
        bool drawn = false;
        bool no_glyphs = false;
        if (variant != nullptr) {
            IDWriteFontCollection* collection = CollectionFor(family->source);
            if (collection != nullptr) {
                const ui::SpecimenStyle style = SpecimenStyleFor(*family, *variant, collection);
                if (renderer_.specimen_covers_any(sample, style)) {
                    drawn = renderer_.draw_specimen(sample, text_rect,
                                                    static_cast<float>(settings_.specimen_size),
                                                    style, theme_.text,
                                                    DWRITE_TEXT_ALIGNMENT_LEADING,
                                                    DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true, true);
                } else {
                    no_glyphs = true;
                }
            }
        }
        if (!drawn) {
            renderer_.draw_text(
                core::tr(no_glyphs ? L"This typeface has no glyphs for the sample text."
                                   : L"Preview unavailable"),
                text_rect, 12.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_muted,
                DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        }
    }

    // Size slider.
    renderer_.draw_tracked_text(core::tr(L"SIZE"), DetailToWindow(size_caption_rect_), 9.0f,
                                DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text_muted, 1.4f);
    renderer_.draw_text(
        core::tr(L"{} px", { core::format_uint(static_cast<std::uint64_t>(settings_.specimen_size)) }),
        DetailToWindow(size_value_rect_), 11.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_secondary,
        DWRITE_TEXT_ALIGNMENT_TRAILING);
    {
        const D2D1_RECT_F track = DetailToWindow(size_track_rect_);
        const float cy = (track.top + track.bottom) * 0.5f;
        const float rail_left = track.left + ui::kSliderThumb + 2.0f;
        const float rail_right = track.right - ui::kSliderThumb - 2.0f;
        const float t = std::clamp(
            static_cast<float>(settings_.specimen_size - core::kMinSpecimenSize) /
                static_cast<float>(core::kMaxSpecimenSize - core::kMinSpecimenSize),
            0.0f, 1.0f);
        const float thumb_x = rail_left + (rail_right - rail_left) * t;
        if (ID2D1SolidColorBrush* rail = renderer_.brush(theme_.border)) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(rail_left, cy - 2.0f, rail_right, cy + 2.0f), 2.0f,
                                  2.0f),
                rail);
        }
        if (thumb_x > rail_left + 0.5f) {
            if (ID2D1SolidColorBrush* filled = renderer_.brush(theme_.accent)) {
                target->FillRoundedRectangle(
                    D2D1::RoundedRect(D2D1::RectF(rail_left, cy - 2.0f, thumb_x, cy + 2.0f), 2.0f,
                                      2.0f),
                    filled);
            }
        }
        if (ID2D1SolidColorBrush* thumb = renderer_.brush(theme_.accent)) {
            const float radius = (slider_hovered_ || drag_ == DragKind::Slider ? ui::kSliderThumbHover
                                                                              : ui::kSliderThumb) *
                                 0.5f;
            target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(thumb_x, cy), radius, radius), thumb);
        }
    }

    // Style chips.
    renderer_.draw_tracked_text(core::tr(L"STYLES"), DetailToWindow(styles_label_rect_), 9.0f,
                                DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text_muted, 1.4f);
    for (const ChipLayout& chip : chip_layouts_) {
        if (chip.variant_index < 0 ||
            static_cast<std::size_t>(chip.variant_index) >= family->variants.size()) {
            continue;
        }
        const bool selected = variant_index_ == chip.variant_index;
        const bool hovered = hovered_chip_ == chip.variant_index;
        const D2D1_RECT_F rect = DetailToWindow(chip.rect);
        D2D1_COLOR_F fill_color = theme_.raised;
        if (selected) {
            fill_color = theme_.accent_soft;
        } else if (hovered) {
            fill_color = theme_.hover;
        }
        if (ID2D1SolidColorBrush* fill = renderer_.brush(fill_color)) {
            target->FillRoundedRectangle(D2D1::RoundedRect(rect, ui::kButtonRadius, ui::kButtonRadius),
                                         fill);
        }
        if (ID2D1SolidColorBrush* border =
                renderer_.brush(selected ? theme_.accent : theme_.border)) {
            target->DrawRoundedRectangle(
                D2D1::RoundedRect(ui::inset(rect, 0.5f), ui::kButtonRadius, ui::kButtonRadius),
                border, 1.0f);
        }
        if (selected && focus_ == FocusArea::Detail) {
            if (ID2D1SolidColorBrush* ring = renderer_.brush(theme_.accent)) {
                const D2D1_RECT_F outer = ui::inset(rect, -kFocusRingOffset);
                target->DrawRoundedRectangle(
                    D2D1::RoundedRect(outer, ui::kButtonRadius + kFocusRingOffset,
                                      ui::kButtonRadius + kFocusRingOffset),
                    ring, kFocusRingWidth);
            }
        }
        const std::wstring label =
            variant_label(family->variants[static_cast<std::size_t>(chip.variant_index)], *family);
        renderer_.draw_text(label, rect, 12.0f, DWRITE_FONT_WEIGHT_MEDIUM,
                            selected ? theme_.accent
                                     : (hovered ? theme_.text : theme_.text_secondary),
                            DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    // Variable axes.
    if (!axis_rows_.empty()) {
        renderer_.draw_tracked_text(core::tr(L"VARIABLE AXES"), DetailToWindow(axes_label_rect_),
                                    9.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text_muted, 1.4f);
        for (const AxisRow& axis : axis_rows_) {
            renderer_.draw_text(axis.text, DetailToWindow(axis.rect), 11.5f,
                                DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_secondary);
        }
    }

    // About metadata.
    renderer_.draw_tracked_text(core::tr(L"ABOUT"), DetailToWindow(about_label_rect_), 9.0f,
                                DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text_muted, 1.4f);
    for (const TextRow& row : text_rows_) {
        renderer_.draw_text(row.key, DetailToWindow(row.key_rect), 10.5f,
                            DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_muted,
                            DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        renderer_.draw_text(row.value, DetailToWindow(row.value_rect), 12.0f,
                            DWRITE_FONT_WEIGHT_MEDIUM, theme_.text,
                            DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
    }
}

void MainWindow::PaintActionBar() {
    ID2D1HwndRenderTarget* target = renderer_.target();
    if (target == nullptr) {
        return;
    }
    if (ID2D1SolidColorBrush* fill = renderer_.brush(theme_.chrome)) {
        target->FillRectangle(action_bar_rect_, fill);
    }
    if (ID2D1SolidColorBrush* border = renderer_.brush(theme_.border)) {
        target->DrawLine(D2D1::Point2F(action_bar_rect_.left, action_bar_rect_.top + 0.5f),
                         D2D1::Point2F(action_bar_rect_.right, action_bar_rect_.top + 0.5f), border,
                         1.0f);
    }
    const core::FontFamily* family = CurrentFamily();
    if (family == nullptr) {
        return;
    }

    if (show_system_label_) {
        const float cy = (action_bar_rect_.top + action_bar_rect_.bottom) * 0.5f;
        const float left = action_bar_rect_.left + ui::kSidePadding;
        ui::draw_icon(renderer_, Icon::Info,
                      D2D1::RectF(left, cy - 7.0f, left + 14.0f, cy + 7.0f), theme_.text_muted, 1.3f);
        renderer_.draw_text(core::tr(L"System font"),
                            D2D1::RectF(left + 22.0f, action_bar_rect_.top, action_bar_rect_.right,
                                        action_bar_rect_.bottom),
                            11.5f, DWRITE_FONT_WEIGHT_MEDIUM, theme_.text_muted);
    }

    const auto paint_button = [&](const D2D1_RECT_F& rect, Icon icon, const std::wstring& label,
                                  int kind, DWRITE_FONT_WEIGHT weight, bool hovered,
                                  bool pressed) {
        D2D1_COLOR_F fill_color = theme_.content;
        D2D1_COLOR_F content = theme_.text;
        D2D1_COLOR_F glyph = theme_.text_secondary;
        bool has_border = true;
        if (kind == 1) {
            fill_color = pressed ? ui::mix_color(theme_.accent, theme_.window, 0.18f)
                                 : (hovered ? theme_.accent_hover : theme_.accent);
            content = theme_.on_accent;
            glyph = theme_.on_accent;
            has_border = false;
        } else if (kind == 2) {
            fill_color = pressed ? ui::mix_color(theme_.danger, theme_.window, 0.18f)
                                 : (hovered ? theme_.danger_hover : theme_.danger);
            content = theme_.on_danger;
            glyph = theme_.on_danger;
            has_border = false;
        } else if (pressed) {
            fill_color = theme_.active;
        } else if (hovered) {
            fill_color = theme_.hover;
        }
        if (ID2D1SolidColorBrush* fill = renderer_.brush(fill_color)) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(rect, ui::kButtonRadius, ui::kButtonRadius), fill);
        }
        if (has_border) {
            if (ID2D1SolidColorBrush* border = renderer_.brush(theme_.border)) {
                target->DrawRoundedRectangle(
                    D2D1::RoundedRect(ui::inset(rect, 0.5f), ui::kButtonRadius, ui::kButtonRadius),
                    border, 1.0f);
            }
        }
        const float cy = (rect.top + rect.bottom) * 0.5f;
        ui::draw_icon(renderer_, icon,
                      D2D1::RectF(rect.left + 12.0f, cy - 7.0f, rect.left + 26.0f, cy + 7.0f), glyph,
                      1.3f);
        renderer_.draw_text(label,
                            D2D1::RectF(rect.left + 32.0f, rect.top, rect.right - 10.0f, rect.bottom),
                            12.0f, weight, content);
    };

    if (show_install_button_) {
        paint_button(install_button_rect_, Icon::Download, core::tr(L"Install"), 1,
                     DWRITE_FONT_WEIGHT_SEMI_BOLD, hovered_action_ == Action::Install,
                     pressed_action_ == Action::Install);
    } else if (show_uninstall_button_) {
        paint_button(install_button_rect_, Icon::Trash, core::tr(L"Uninstall"), 2,
                     DWRITE_FONT_WEIGHT_SEMI_BOLD, hovered_action_ == Action::Install,
                     pressed_action_ == Action::Install);
    }

    if (ui::rect_width(copy_button_rect_) > 0.0f) {
        paint_button(copy_button_rect_, Icon::Copy, core::tr(L"Copy CSS"), 0,
                     DWRITE_FONT_WEIGHT_MEDIUM, hovered_action_ == Action::CopyCss,
                     pressed_action_ == Action::CopyCss);
    }
    if (ui::rect_width(reveal_button_rect_) > 0.0f) {
        paint_button(reveal_button_rect_, Icon::Folder, core::tr(L"Reveal in Explorer"), 0,
                     DWRITE_FONT_WEIGHT_MEDIUM, hovered_action_ == Action::Reveal,
                     pressed_action_ == Action::Reveal);
    }
    if (ui::rect_width(favorite_button_rect_) > 0.0f) {
        const D2D1_RECT_F rect = favorite_button_rect_;
        const bool favorite = IsFavorite(*family);
        const bool hovered = hovered_action_ == Action::Favorite;
        const bool pressed = pressed_action_ == Action::Favorite;
        D2D1_COLOR_F fill_color = theme_.content;
        if (favorite) {
            fill_color = pressed ? theme_.active : (hovered ? theme_.selection : theme_.accent_soft);
        } else if (pressed) {
            fill_color = theme_.active;
        } else if (hovered) {
            fill_color = theme_.hover;
        }
        if (ID2D1SolidColorBrush* fill = renderer_.brush(fill_color)) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(rect, ui::kButtonRadius, ui::kButtonRadius), fill);
        }
        if (ID2D1SolidColorBrush* border =
                renderer_.brush(favorite ? theme_.accent : theme_.border)) {
            target->DrawRoundedRectangle(
                D2D1::RoundedRect(ui::inset(rect, 0.5f), ui::kButtonRadius, ui::kButtonRadius),
                border, 1.0f);
        }
        ui::draw_icon(renderer_, favorite ? Icon::StarFilled : Icon::Star, ui::inset(rect, 8.0f),
                      favorite ? theme_.accent : (hovered ? theme_.text : theme_.text_secondary),
                      1.3f);
    }
}

void MainWindow::PaintStatusBar() {
    ID2D1HwndRenderTarget* target = renderer_.target();
    if (target == nullptr) {
        return;
    }
    if (ID2D1SolidColorBrush* fill = renderer_.brush(theme_.chrome)) {
        target->FillRectangle(status_rect_, fill);
    }
    if (ID2D1SolidColorBrush* border = renderer_.brush(theme_.border)) {
        target->DrawLine(D2D1::Point2F(status_rect_.left, status_rect_.top + 0.5f),
                         D2D1::Point2F(status_rect_.right, status_rect_.top + 0.5f), border, 1.0f);
    }
    const bool has_message = !status_message_.empty();
    const std::wstring& text = has_message ? status_message_ : default_status_;
    if (!text.empty()) {
        renderer_.draw_text(text,
                            D2D1::RectF(status_rect_.left + ui::kSidePadding, status_rect_.top,
                                        status_rect_.right - ui::kSidePadding, status_rect_.bottom),
                            10.5f, DWRITE_FONT_WEIGHT_MEDIUM,
                            has_message ? theme_.text_secondary : theme_.text_muted);
    }
}

void MainWindow::PaintScrollbar(D2D1_RECT_F viewport, float content_height, int scroll,
                                bool hovered) {
    const ScrollMetrics metrics = scroll_metrics(viewport, content_height, scroll);
    if (!metrics.active) {
        return;
    }
    ID2D1SolidColorBrush* brush =
        renderer_.brush(hovered ? theme_.scrollbar_hover : theme_.scrollbar);
    if (brush == nullptr) {
        return;
    }
    renderer_.target()->FillRoundedRectangle(
        D2D1::RoundedRect(metrics.thumb, ui::kScrollbarWidth * 0.5f, ui::kScrollbarWidth * 0.5f),
        brush);
}

} // namespace ut::app
