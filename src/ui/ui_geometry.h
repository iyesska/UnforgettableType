#pragma once

#include <d2d1.h>

#include <algorithm>

namespace ut::ui {

struct Modifiers {
    bool shift = false;
    bool ctrl = false;
    bool alt = false;
};

inline bool contains(D2D1_RECT_F rect, float x, float y) {
    return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom;
}

inline bool contains(D2D1_RECT_F rect, D2D1_POINT_2F point) {
    return contains(rect, point.x, point.y);
}

inline D2D1_RECT_F inset(D2D1_RECT_F rect, float amount) {
    return D2D1::RectF(rect.left + amount, rect.top + amount, rect.right - amount,
                       rect.bottom - amount);
}

inline D2D1_RECT_F inset(D2D1_RECT_F rect, float horizontal, float vertical) {
    return D2D1::RectF(rect.left + horizontal, rect.top + vertical, rect.right - horizontal,
                       rect.bottom - vertical);
}

inline float rect_width(D2D1_RECT_F rect) {
    return std::max(0.0f, rect.right - rect.left);
}

inline float rect_height(D2D1_RECT_F rect) {
    return std::max(0.0f, rect.bottom - rect.top);
}

inline D2D1_RECT_F translated(D2D1_RECT_F rect, float dx, float dy) {
    return D2D1::RectF(rect.left + dx, rect.top + dy, rect.right + dx, rect.bottom + dy);
}

// Chrome.
constexpr float kTitleBarHeight = 46.0f;
constexpr float kTitleBarControlsWidth = 138.0f;
constexpr float kToolbarHeight = 52.0f;
constexpr float kStatusBarHeight = 28.0f;
constexpr float kSidebarWidth = 216.0f;
constexpr float kActionBarHeight = 52.0f;

// Shared controls.
constexpr float kButtonHeight = 30.0f;
constexpr float kButtonRadius = 7.0f;
constexpr float kFieldHeight = 32.0f;
constexpr float kFieldRadius = 8.0f;
constexpr float kCardRadius = 9.0f;
constexpr float kDialogRadius = 10.0f;
constexpr float kSidePadding = 16.0f;
constexpr float kToolbarButton = 30.0f;
constexpr float kToolbarGap = 4.0f;

// Sidebar.
constexpr float kSidebarItemHeight = 34.0f;
constexpr float kSidebarItemRadius = 7.0f;
constexpr float kSidebarPadding = 12.0f;
constexpr float kSidebarSectionGap = 22.0f;

// Font list.
constexpr float kListRowHeight = 78.0f;
constexpr float kListRowGap = 6.0f;
constexpr float kListRowRadius = 8.0f;
constexpr float kListTopPadding = 10.0f;
constexpr float kListBottomPadding = 16.0f;
constexpr float kListSidePadding = 12.0f;
constexpr float kListSpecimenSize = 24.0f;
constexpr float kListMinWidth = 300.0f;
constexpr float kListMaxWidth = 420.0f;
constexpr float kListScrollStep = 60.0f;

// Detail pane.
constexpr float kDetailPadding = 20.0f;
constexpr float kDetailGutter = 24.0f;
constexpr float kSpecimenMinHeight = 150.0f;
constexpr float kChipHeight = 30.0f;
constexpr float kChipGap = 8.0f;
constexpr float kSliderHeight = 4.0f;
constexpr float kSliderThumb = 10.0f;
constexpr float kSliderThumbHover = 12.0f;
constexpr float kAboutKeyWidth = 96.0f;
constexpr float kDetailScrollPadding = 10.0f;
constexpr float kDetailBottomPadding = 24.0f;
constexpr float kScrollbarWidth = 6.0f;
constexpr float kScrollbarHitWidth = 16.0f;
constexpr float kScrollbarTrackInset = 4.0f;
constexpr float kScrollbarMinThumb = 28.0f;

// Dialogs.
constexpr float kDialogWidth = 440.0f;
constexpr float kDialogPadding = 24.0f;
constexpr float kDialogButtonHeight = 34.0f;
constexpr float kDialogButtonGap = 8.0f;

// Window minima.
constexpr float kMinWindowWidth = 900.0f;
constexpr float kMinWindowHeight = 600.0f;

} // namespace ut::ui
