#pragma once

#include "ui/rendering/renderer.h"
#include "ui/theme/theme.h"

#include <d2d1.h>

namespace ut::ui {

/// The layered shadow used by menus, tooltips and floating panels. Rings grow by 1.8 DIP and
/// fade as they move away from the surface.
inline void paint_floating_shadow(Renderer& renderer, D2D1_RECT_F rect, int rings,
                                  const Theme& theme, float radius) {
    ID2D1HwndRenderTarget* target = renderer.target();
    if (target == nullptr) {
        return;
    }
    for (int ring = rings; ring >= 1; --ring) {
        const float spread = static_cast<float>(ring) * 1.8f;
        const D2D1_RECT_F expanded = D2D1::RectF(rect.left - spread, rect.top - spread + 1.0f,
                                                 rect.right + spread, rect.bottom + spread + 2.0f);
        const float alpha = 0.10f / static_cast<float>(ring);
        if (ID2D1SolidColorBrush* brush = renderer.brush(with_alpha(theme.shadow, alpha))) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(expanded, radius + spread * 0.5f, radius + spread * 0.5f),
                brush);
        }
    }
}

} // namespace ut::ui
