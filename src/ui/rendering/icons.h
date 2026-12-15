#pragma once

#include "ui/rendering/renderer.h"

#include <d2d1.h>

namespace ut::ui {

enum class Icon {
    None,
    Minimize,
    Maximize,
    Restore,
    Close,
    Search,
    Star,
    StarFilled,
    Download,
    Trash,
    Folder,
    Copy,
    Plus,
    Pencil,
    Gear,
    Refresh,
    Check,
    Alert,
    External,
    More,
    ChevronDown,
    Info,
    Type,
};

/// Draws an outline icon from the shared 24-unit grid scaled into bounds.
void draw_icon(Renderer& renderer, Icon icon, D2D1_RECT_F bounds, D2D1_COLOR_F color,
               float stroke = 1.35f);

} // namespace ut::ui
