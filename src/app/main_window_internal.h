#pragma once

#include "app/main_window.h"
#include "core/text/format.h"
#include "core/text/localization.h"
#include "core/text/utf8.h"
#include "ui/rendering/renderer.h"
#include "ui/ui_geometry.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

namespace ut::app::detail {

inline constexpr UINT kFontsReadyMessage = WM_APP + 1;
inline constexpr UINT kActionDoneMessage = WM_APP + 2;
inline constexpr UINT_PTR kCaretTimer = 1;
inline constexpr UINT_PTR kStatusTimer = 2;
inline constexpr UINT_PTR kScreenshotTimer = 3;
inline constexpr UINT kCaretBlinkMs = 530;
inline constexpr UINT kStatusDurationMs = 3200;
inline constexpr int kSearchMaxLength = 120;
inline constexpr float kDetailScrollStep = 64.0f;

struct ScrollMetrics {
    bool active = false;
    D2D1_RECT_F thumb{};
    float track_top = 0.0f;
    float track_height = 1.0f;
    float thumb_height = 0.0f;
    float max_scroll = 0.0f;
};

inline ScrollMetrics scroll_metrics(D2D1_RECT_F viewport, float content_height, int scroll) {
    ScrollMetrics metrics;
    const float viewport_height = ui::rect_height(viewport);
    if (content_height <= viewport_height + 0.5f || viewport_height <= 1.0f) {
        return metrics;
    }
    metrics.active = true;
    metrics.max_scroll = content_height - viewport_height;
    metrics.track_top = viewport.top + ui::kScrollbarTrackInset;
    metrics.track_height =
        std::max(1.0f, viewport_height - 2.0f * ui::kScrollbarTrackInset);
    metrics.thumb_height = std::clamp(metrics.track_height * viewport_height / content_height,
                                      ui::kScrollbarMinThumb, metrics.track_height);
    const float ratio =
        std::clamp(static_cast<float>(scroll) / metrics.max_scroll, 0.0f, 1.0f);
    const float thumb_top =
        metrics.track_top + (metrics.track_height - metrics.thumb_height) * ratio;
    const float thumb_right = viewport.right - 3.0f;
    metrics.thumb = D2D1::RectF(thumb_right - ui::kScrollbarWidth, thumb_top, thumb_right,
                                thumb_top + metrics.thumb_height);
    return metrics;
}

inline D2D1_RECT_F search_text_rect(D2D1_RECT_F search, bool has_query) {
    const float right = search.right - (has_query ? 32.0f : 10.0f);
    return D2D1::RectF(search.left + 34.0f, search.top + 1.0f, right, search.bottom - 1.0f);
}

inline float search_caret_pixel(ui::Renderer& renderer, const std::wstring& query, int caret) {
    const int length = static_cast<int>(query.size());
    caret = std::clamp(caret, 0, length);
    if (caret == 0) {
        return 0.0f;
    }
    return renderer.measure_text(
        std::wstring_view(query).substr(0, static_cast<std::size_t>(caret)), 12.5f,
        DWRITE_FONT_WEIGHT_MEDIUM);
}

inline float search_scroll_offset(ui::Renderer& renderer, const std::wstring& query, int caret,
                                  float available_width) {
    if (query.empty()) {
        return 0.0f;
    }
    return std::max(0.0f, search_caret_pixel(renderer, query, caret) -
                              std::max(1.0f, available_width));
}

inline std::wstring variant_label(const core::FontVariant& variant,
                                  const core::FontFamily& family) {
    std::wstring label = core::trim(variant.face_name);
    if (label.empty()) {
        label = core::trim(variant.full_name);
    }
    if (label.empty()) {
        label = family.name;
    }
    return label;
}

inline std::wstring source_label(const core::FontFamily& family) {
    if (family.source == core::FontSource::File) {
        return core::tr(L"Font file");
    }
    return family.per_user ? core::tr(L"Installed for your account")
                           : core::tr(L"Installed on this PC");
}

inline std::wstring family_meta(const core::FontFamily& family) {
    return source_label(family) + L"  \u00B7  " +
           core::count_text(family.variants.size(), L"{} style", L"{} styles");
}

inline std::wstring axis_number(float value) {
    if (std::fabs(value) < 0.005f) {
        value = 0.0f;
    }
    wchar_t buffer[32] = {};
    const int count = swprintf(buffer, 32, L"%.2f", static_cast<double>(value));
    std::wstring text =
        count > 0 ? std::wstring(buffer, static_cast<std::size_t>(count)) : L"0";
    while (text.size() > 1 && text.back() == L'0') {
        text.pop_back();
    }
    if (!text.empty() && text.back() == L'.') {
        text.pop_back();
    }
    return text;
}

inline float action_button_width(ui::Renderer& renderer, const std::wstring& label,
                                 DWRITE_FONT_WEIGHT weight) {
    constexpr float kLeft = 12.0f + 14.0f + 6.0f;
    constexpr float kRight = 14.0f;
    return kLeft + renderer.measure_text(label, 12.0f, weight) + kRight;
}

} // namespace ut::app::detail
