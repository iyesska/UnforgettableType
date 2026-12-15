#include "app/dialog.h"

#include "core/text/localization.h"
#include "core/text/utf8.h"
#include "ui/rendering/icons.h"
#include "ui/ui_geometry.h"

#include <commctrl.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace ut::app {
namespace {

constexpr wchar_t kDialogClass[] = L"UnforgettableTypeDialog";
constexpr int kEditId = 1001;
constexpr int kButtonCancel = 1;
constexpr int kButtonPrimary = 2;
constexpr int kFirstChip = 10;

COLORREF to_gdi(D2D1_COLOR_F color) {
    const auto channel = [](float value) -> BYTE {
        return static_cast<BYTE>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
    };
    return RGB(channel(color.r), channel(color.g), channel(color.b));
}

} // namespace

Dialog::~Dialog() {
    Shutdown();
}

bool Dialog::Initialize(HINSTANCE instance, HWND owner, std::wstring& error) {
    owner_ = owner;
    instance_ = instance;
    edit_brush_ = CreateSolidBrush(to_gdi(theme_.content));

    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_DROPSHADOW;
    window_class.lpfnWndProc = &Dialog::WindowProc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.lpszClassName = kDialogClass;
    if (RegisterClassExW(&window_class) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        error = core::tr(L"The dialog window class could not be registered.");
        return false;
    }

    window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kDialogClass, L"", WS_POPUP, 0,
                              0, 10, 10, owner, nullptr, instance, this);
    if (window_ == nullptr) {
        error = core::tr(L"The dialog window could not be created.");
        return false;
    }
    if (!renderer_.Initialize(window_, error)) {
        return false;
    }

    edit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, window_,
                            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kEditId)), instance_,
                            nullptr);
    if (edit_ != nullptr) {
        SetWindowSubclass(edit_, &Dialog::EditProc, 1, reinterpret_cast<DWORD_PTR>(this));
        SendMessageW(edit_, EM_SETLIMITTEXT, 512, 0);
    }
    ShowWindow(window_, SW_HIDE);
    return true;
}

void Dialog::Shutdown() {
    if (open_) {
        Close();
    }
    if (edit_ != nullptr && IsWindow(edit_) != FALSE) {
        RemoveWindowSubclass(edit_, &Dialog::EditProc, 1);
        DestroyWindow(edit_);
    }
    edit_ = nullptr;
    if (edit_font_ != nullptr) {
        DeleteObject(edit_font_);
        edit_font_ = nullptr;
    }
    if (edit_brush_ != nullptr) {
        DeleteObject(edit_brush_);
        edit_brush_ = nullptr;
    }
    renderer_.Shutdown();
    if (window_ != nullptr && IsWindow(window_) != FALSE) {
        DestroyWindow(window_);
    }
    window_ = nullptr;
}

void Dialog::SetTheme(const ui::Theme& theme) {
    theme_ = theme;
    if (edit_brush_ != nullptr) {
        DeleteObject(edit_brush_);
    }
    edit_brush_ = CreateSolidBrush(to_gdi(theme_.content));
    if (open_) {
        InvalidateRect(window_, nullptr, FALSE);
        if (edit_ != nullptr) {
            InvalidateRect(edit_, nullptr, TRUE);
        }
    }
}

bool Dialog::open() const noexcept {
    return open_;
}

float Dialog::Scale() const {
    if (owner_ != nullptr) {
        const UINT dpi = GetDpiForWindow(owner_);
        if (dpi > 0) {
            return static_cast<float>(dpi) / 96.0f;
        }
    }
    return 1.0f;
}

float Dialog::ButtonWidth(const std::wstring& label, float minimum) const {
    return std::max(minimum,
                    renderer_.measure_text(label, 12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD) + 36.0f);
}

void Dialog::Show(const DialogSpec& spec, Handler handler) {
    if (window_ == nullptr) {
        return;
    }
    spec_ = spec;
    kind_ = spec.kind;
    handler_ = std::move(handler);
    error_.clear();
    hovered_ = 0;
    pressed_ = 0;
    theme_choice_ = std::clamp(spec.theme_choice, 0, 2);
    language_choice_ = std::clamp(spec.language_choice, 0, 2);

    if (spec_.cancel_label.empty()) {
        spec_.cancel_label = core::tr(L"Cancel");
    }
    if (spec_.primary_label.empty()) {
        spec_.primary_label = kind_ == DialogKind::Settings ? core::tr(L"Done")
                               : kind_ == DialogKind::Input  ? core::tr(L"Save")
                                                             : core::tr(L"Close");
    }

    chips_.clear();
    if (kind_ == DialogKind::Settings) {
        const std::wstring labels[6] = {
            core::tr(L"System"), core::tr(L"Dark"),       core::tr(L"Light"),
            core::tr(L"System"), core::tr(L"English"),    core::tr(L"Spanish"),
        };
        for (int index = 0; index < 6; ++index) {
            ChoiceChip chip;
            chip.group = index / 3;
            chip.value = index % 3;
            chip.id = kFirstChip + index;
            chip.label = labels[index];
            chips_.push_back(std::move(chip));
        }
    }

    if (edit_ != nullptr) {
        if (kind_ == DialogKind::Input) {
            SetWindowTextW(edit_, spec_.initial_text.c_str());
            ShowWindow(edit_, SW_SHOW);
        } else {
            ShowWindow(edit_, SW_HIDE);
        }
    }
    SetWindowTextW(window_, spec_.title.c_str());
    Layout();
    if (edit_ != nullptr && kind_ == DialogKind::Input) {
        UpdateEditBounds();
    }

    open_ = true;
    switch (kind_) {
    case DialogKind::Message:
        focus_ = kButtonPrimary;
        break;
    case DialogKind::Confirm:
        focus_ = spec_.destructive ? kButtonCancel : kButtonPrimary;
        break;
    case DialogKind::Input:
        focus_ = 0;
        break;
    case DialogKind::Settings:
        focus_ = kFirstChip + theme_choice_;
        break;
    }

    PositionWindow();
    SetForegroundWindow(window_);
    if (kind_ == DialogKind::Input && edit_ != nullptr) {
        SetFocus(edit_);
        SendMessageW(edit_, EM_SETSEL, 0, -1);
    } else {
        SetFocus(window_);
    }
    InvalidateRect(window_, nullptr, FALSE);
}

void Dialog::Close() {
    if (!open_) {
        return;
    }
    open_ = false;
    if (edit_ != nullptr) {
        ShowWindow(edit_, SW_HIDE);
    }
    EnableWindow(owner_, TRUE);
    ShowWindow(window_, SW_HIDE);
    if (owner_ != nullptr) {
        SetForegroundWindow(owner_);
    }
    handler_ = {};
    chips_.clear();
}

void Dialog::Layout() {
    width_dip_ = ui::kDialogWidth;
    const float left = ui::kDialogPadding;
    const float right = width_dip_ - ui::kDialogPadding;
    const float content_width = right - left;
    chips_.resize(chips_.size());
    message_rect_ = {};
    footnote_rect_ = {};
    field_rect_ = {};
    hint_rect_ = {};
    theme_label_rect_ = {};
    language_label_rect_ = {};
    cancel_rect_ = {};
    primary_rect_ = {};

    float footer_top = 0.0f;
    switch (kind_) {
    case DialogKind::Message:
    case DialogKind::Confirm: {
        const float message_height =
            std::max(24.0f, renderer_.measure_wrapped_text_height(spec_.message, content_width,
                                                                  11.5f,
                                                                  DWRITE_FONT_WEIGHT_REGULAR));
        message_rect_ = D2D1::RectF(left, 56.0f, right, 56.0f + message_height);
        float content_bottom = message_rect_.bottom;
        if (!spec_.footnote.empty()) {
            const float footnote_height =
                std::max(21.0f, renderer_.measure_wrapped_text_height(
                                    spec_.footnote, content_width, 10.5f,
                                    DWRITE_FONT_WEIGHT_REGULAR));
            footnote_rect_ = D2D1::RectF(left, content_bottom + 10.0f, right,
                                         content_bottom + 10.0f + footnote_height);
            content_bottom = footnote_rect_.bottom;
        }
        footer_top = content_bottom + 20.0f;
        height_dip_ = std::max(176.0f, footer_top + ui::kDialogButtonHeight + 24.0f);
        break;
    }
    case DialogKind::Input: {
        field_rect_ = D2D1::RectF(left, 58.0f, right, 58.0f + ui::kDialogButtonHeight);
        hint_rect_ = D2D1::RectF(left, 102.0f, right, 122.0f);
        footer_top = 138.0f;
        height_dip_ = footer_top + ui::kDialogButtonHeight + 24.0f;
        break;
    }
    case DialogKind::Settings: {
        theme_label_rect_ = D2D1::RectF(left, 56.0f, right, 74.0f);
        float x = left;
        for (std::size_t index = 0; index < chips_.size(); ++index) {
            ChoiceChip& chip = chips_[index];
            if (index == 3) {
                x = left;
            }
            const float chip_width =
                std::max(76.0f, renderer_.measure_text(chip.label, 12.5f,
                                                       DWRITE_FONT_WEIGHT_MEDIUM) + 28.0f);
            const float y = index < 3 ? 78.0f : 150.0f;
            chip.rect = D2D1::RectF(x, y, x + chip_width, y + ui::kChipHeight);
            x += chip_width + ui::kChipGap;
        }
        language_label_rect_ = D2D1::RectF(left, 128.0f, right, 146.0f);
        footer_top = 200.0f;
        height_dip_ = footer_top + ui::kDialogButtonHeight + 24.0f;
        break;
    }
    }

    if (kind_ != DialogKind::Message) {
        const float cancel_width = ButtonWidth(spec_.cancel_label, 84.0f);
        cancel_rect_ = D2D1::RectF(right - cancel_width, footer_top, right,
                                   footer_top + ui::kDialogButtonHeight);
    }
    const float primary_width = ButtonWidth(spec_.primary_label, 92.0f);
    const float primary_right =
        kind_ == DialogKind::Message ? right : cancel_rect_.left - ui::kDialogButtonGap;
    primary_rect_ = D2D1::RectF(primary_right - primary_width, footer_top, primary_right,
                                footer_top + ui::kDialogButtonHeight);
}

void Dialog::UpdateEditBounds() {
    if (edit_ == nullptr) {
        return;
    }
    const float scale = Scale();
    const RECT rect{
        static_cast<LONG>(std::lround((field_rect_.left + 1.0f) * scale)),
        static_cast<LONG>(std::lround((field_rect_.top + 1.0f) * scale)),
        static_cast<LONG>(std::lround((field_rect_.right - 1.0f) * scale)),
        static_cast<LONG>(std::lround((field_rect_.bottom - 1.0f) * scale)),
    };
    SetWindowPos(edit_, nullptr, rect.left, rect.top, rect.right - rect.left,
                 rect.bottom - rect.top, SWP_NOZORDER | SWP_NOACTIVATE);

    HFONT font = CreateFontW(-std::lround(12.5f * scale), 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Manrope");
    SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    if (edit_font_ != nullptr) {
        DeleteObject(edit_font_);
    }
    edit_font_ = font;
    SendMessageW(edit_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                 MAKELPARAM(std::lround(10.0f * scale), std::lround(10.0f * scale)));
}

void Dialog::PositionWindow() {
    const float scale = Scale();
    const UINT dpi = static_cast<UINT>(std::lround(scale * 96.0f));
    const int pixel_width = std::max(1, static_cast<int>(std::lround(width_dip_ * scale)));
    const int pixel_height = std::max(1, static_cast<int>(std::lround(height_dip_ * scale)));

    RECT owner_rect{};
    GetClientRect(owner_, &owner_rect);
    POINT origin{ 0, 0 };
    ClientToScreen(owner_, &origin);
    const int owner_width = owner_rect.right - owner_rect.left;
    const int owner_height = owner_rect.bottom - owner_rect.top;
    int x = origin.x + (owner_width - pixel_width) / 2;
    int y = origin.y + (owner_height - pixel_height) / 2;

    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    const HMONITOR handle = MonitorFromWindow(owner_, MONITOR_DEFAULTTONEAREST);
    if (handle != nullptr && GetMonitorInfoW(handle, &monitor) != FALSE) {
        const int margin = static_cast<int>(std::lround(8.0f * scale));
        const int work_left = static_cast<int>(monitor.rcWork.left);
        const int work_top = static_cast<int>(monitor.rcWork.top);
        const int work_right = static_cast<int>(monitor.rcWork.right);
        const int work_bottom = static_cast<int>(monitor.rcWork.bottom);
        x = std::clamp(x, work_left + margin,
                       std::max(work_left + margin, work_right - pixel_width - margin));
        y = std::clamp(y, work_top + margin,
                       std::max(work_top + margin, work_bottom - pixel_height - margin));
    }

    const int radius = std::max(2, static_cast<int>(std::lround(ui::kDialogRadius * scale)));
    HRGN region = CreateRoundRectRgn(0, 0, pixel_width + 1, pixel_height + 1, radius, radius);
    SetWindowRgn(window_, region, FALSE);

    EnableWindow(owner_, FALSE);
    SetWindowPos(window_, HWND_TOPMOST, x, y, pixel_width, pixel_height, SWP_SHOWWINDOW);
    renderer_.Resize(static_cast<UINT>(pixel_width), static_cast<UINT>(pixel_height),
                     static_cast<float>(dpi));
    InvalidateRect(window_, nullptr, FALSE);
}

int Dialog::HitTest(float x, float y) const {
    if (ui::contains(cancel_rect_, x, y)) {
        return kButtonCancel;
    }
    if (ui::contains(primary_rect_, x, y)) {
        return kButtonPrimary;
    }
    for (const ChoiceChip& chip : chips_) {
        if (ui::contains(chip.rect, x, y)) {
            return chip.id;
        }
    }
    return 0;
}

std::vector<int> Dialog::FocusOrder() const {
    switch (kind_) {
    case DialogKind::Message:
        return { kButtonPrimary };
    case DialogKind::Confirm:
        return { kButtonCancel, kButtonPrimary };
    case DialogKind::Input:
        return { 0, kButtonCancel, kButtonPrimary };
    case DialogKind::Settings: {
        std::vector<int> order;
        for (const ChoiceChip& chip : chips_) {
            order.push_back(chip.id);
        }
        order.push_back(kButtonCancel);
        order.push_back(kButtonPrimary);
        return order;
    }
    }
    return {};
}

void Dialog::FocusControl(int id) {
    focus_ = id;
    if (kind_ == DialogKind::Input && id == 0 && edit_ != nullptr) {
        SetFocus(edit_);
    } else if (window_ != nullptr) {
        SetFocus(window_);
    }
    InvalidateRect(window_, nullptr, FALSE);
}

void Dialog::MoveFocus(int delta) {
    const std::vector<int> order = FocusOrder();
    if (order.empty()) {
        return;
    }
    const auto found = std::find(order.begin(), order.end(), focus_);
    int index = found == order.end() ? 0 : static_cast<int>(found - order.begin());
    const int count = static_cast<int>(order.size());
    index = (index + delta) % count;
    if (index < 0) {
        index += count;
    }
    FocusControl(order[static_cast<std::size_t>(index)]);
}

void Dialog::MoveChipFocus(int delta) {
    if (kind_ != DialogKind::Settings || focus_ < kFirstChip ||
        focus_ >= kFirstChip + static_cast<int>(chips_.size())) {
        return;
    }
    const ChoiceChip& current = chips_[static_cast<std::size_t>(focus_ - kFirstChip)];
    const int group = current.group;
    const int value = (current.value + delta + 3) % 3;
    if (group == 0) {
        theme_choice_ = value;
    } else {
        language_choice_ = value;
    }
    FocusControl(kFirstChip + group * 3 + value);
}

void Dialog::Activate(int id) {
    if (id == kButtonCancel) {
        Cancel();
        return;
    }
    if (id == kButtonPrimary) {
        Submit();
        return;
    }
    if (kind_ == DialogKind::Settings && id >= kFirstChip &&
        id < kFirstChip + static_cast<int>(chips_.size())) {
        const ChoiceChip& chip = chips_[static_cast<std::size_t>(id - kFirstChip)];
        if (chip.group == 0) {
            theme_choice_ = chip.value;
        } else {
            language_choice_ = chip.value;
        }
        focus_ = id;
        InvalidateRect(window_, nullptr, FALSE);
    }
}

std::wstring Dialog::CurrentEditText() const {
    if (edit_ == nullptr) {
        return {};
    }
    const int length = GetWindowTextLengthW(edit_);
    if (length <= 0) {
        return {};
    }
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    GetWindowTextW(edit_, text.data(), static_cast<int>(text.size()));
    text.resize(static_cast<std::size_t>(length));
    return text;
}

void Dialog::Submit() {
    if (!open_) {
        return;
    }
    DialogResult result;
    result.confirmed = true;
    if (kind_ == DialogKind::Input) {
        const std::wstring text = core::trim(CurrentEditText());
        if (text.empty()) {
            error_ = core::tr(L"Enter sample text.");
            InvalidateRect(window_, nullptr, FALSE);
            if (edit_ != nullptr) {
                SetFocus(edit_);
            }
            return;
        }
        result.text = text;
    } else if (kind_ == DialogKind::Settings) {
        result.theme_choice = theme_choice_;
        result.language_choice = language_choice_;
    }
    Handler handler = std::move(handler_);
    Close();
    if (handler) {
        handler(result);
    }
}

void Dialog::Cancel() {
    if (!open_) {
        return;
    }
    Handler handler = std::move(handler_);
    Close();
    if (handler) {
        DialogResult result;
        result.confirmed = false;
        handler(result);
    }
}

void Dialog::Paint() {
    if (!open_ || !renderer_.Begin(theme_.raised)) {
        return;
    }
    ID2D1HwndRenderTarget* target = renderer_.target();
    if (target == nullptr) {
        renderer_.End();
        return;
    }

    if (ID2D1SolidColorBrush* border = renderer_.brush(theme_.border_strong)) {
        target->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(0.5f, 0.5f, width_dip_ - 0.5f, height_dip_ - 0.5f),
                              ui::kDialogRadius, ui::kDialogRadius),
            border, 1.0f);
    }

    renderer_.draw_text(spec_.title,
                        D2D1::RectF(ui::kDialogPadding, 22.0f, width_dip_ - ui::kDialogPadding,
                                    46.0f),
                        15.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text);

    switch (kind_) {
    case DialogKind::Message:
    case DialogKind::Confirm:
        renderer_.draw_text(spec_.message, message_rect_, 11.5f, DWRITE_FONT_WEIGHT_REGULAR,
                            theme_.text_secondary, DWRITE_TEXT_ALIGNMENT_LEADING,
                            DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
        if (!spec_.footnote.empty()) {
            renderer_.draw_text(spec_.footnote, footnote_rect_, 10.5f, DWRITE_FONT_WEIGHT_REGULAR,
                                theme_.text_muted, DWRITE_TEXT_ALIGNMENT_LEADING,
                                DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
        }
        break;
    case DialogKind::Input: {
        if (ID2D1SolidColorBrush* fill = renderer_.brush(theme_.content)) {
            target->FillRoundedRectangle(D2D1::RoundedRect(field_rect_, ui::kFieldRadius,
                                                           ui::kFieldRadius),
                                         fill);
        }
        const D2D1_COLOR_F border_color =
            focus_ == 0 ? theme_.accent : theme_.border_strong;
        if (ID2D1SolidColorBrush* border = renderer_.brush(border_color)) {
            target->DrawRoundedRectangle(D2D1::RoundedRect(ui::inset(field_rect_, 0.5f),
                                                           ui::kFieldRadius, ui::kFieldRadius),
                                         border, focus_ == 0 ? 1.5f : 1.0f);
        }
        renderer_.draw_text(error_.empty() ? spec_.hint : error_, hint_rect_, 10.5f,
                            DWRITE_FONT_WEIGHT_REGULAR,
                            error_.empty() ? theme_.text_muted : theme_.danger);
        break;
    }
    case DialogKind::Settings: {
        renderer_.draw_text(core::tr(L"Theme"), theme_label_rect_, 12.0f,
                            DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text_secondary);
        renderer_.draw_text(core::tr(L"Language"), language_label_rect_, 12.0f,
                            DWRITE_FONT_WEIGHT_SEMI_BOLD, theme_.text_secondary);
        for (const ChoiceChip& chip : chips_) {
            const bool selected = (chip.group == 0 ? theme_choice_ : language_choice_) ==
                                  chip.value;
            const bool hovered = hovered_ == chip.id;
            const bool focused = focus_ == chip.id;
            D2D1_COLOR_F fill = selected ? theme_.accent_soft : theme_.content;
            if (hovered && !selected) {
                fill = theme_.hover;
            }
            if (ID2D1SolidColorBrush* brush = renderer_.brush(fill)) {
                target->FillRoundedRectangle(
                    D2D1::RoundedRect(chip.rect, ui::kButtonRadius, ui::kButtonRadius), brush);
            }
            if (ID2D1SolidColorBrush* border =
                    renderer_.brush(selected ? theme_.accent : theme_.border)) {
                target->DrawRoundedRectangle(
                    D2D1::RoundedRect(ui::inset(chip.rect, 0.5f), ui::kButtonRadius,
                                      ui::kButtonRadius),
                    border, 1.0f);
            }
            if (focused) {
                if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.accent)) {
                    const D2D1_RECT_F ring = ui::inset(chip.rect, -2.0f);
                    target->DrawRoundedRectangle(
                        D2D1::RoundedRect(ring, ui::kButtonRadius + 2.0f,
                                          ui::kButtonRadius + 2.0f),
                        brush, 1.5f);
                }
            }
            renderer_.draw_text(chip.label, chip.rect, 12.5f, DWRITE_FONT_WEIGHT_MEDIUM,
                                selected ? theme_.accent : theme_.text,
                                DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        break;
    }
    }

    const auto paint_button = [&](const D2D1_RECT_F& rect, const std::wstring& label, bool primary,
                                  bool focused, bool hovered) {
        D2D1_COLOR_F fill = primary ? (spec_.destructive ? theme_.danger : theme_.accent)
                                    : theme_.content;
        if (hovered) {
            fill = primary ? (spec_.destructive ? theme_.danger_hover : theme_.accent_hover)
                           : theme_.hover;
        }
        if (ID2D1SolidColorBrush* brush = renderer_.brush(fill)) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(rect, ui::kButtonRadius, ui::kButtonRadius), brush);
        }
        if (!primary) {
            if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.border)) {
                target->DrawRoundedRectangle(
                    D2D1::RoundedRect(ui::inset(rect, 0.5f), ui::kButtonRadius, ui::kButtonRadius),
                    brush, 1.0f);
            }
        }
        if (focused) {
            if (ID2D1SolidColorBrush* brush = renderer_.brush(theme_.accent)) {
                target->DrawRoundedRectangle(
                    D2D1::RoundedRect(ui::inset(rect, -2.0f), ui::kButtonRadius + 2.0f,
                                      ui::kButtonRadius + 2.0f),
                    brush, 1.5f);
            }
        }
        const D2D1_COLOR_F text_color =
            primary ? (spec_.destructive ? theme_.on_danger : theme_.on_accent) : theme_.text;
        renderer_.draw_text(label, rect, 12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, text_color,
                            DWRITE_TEXT_ALIGNMENT_CENTER);
    };

    if (kind_ != DialogKind::Message) {
        paint_button(cancel_rect_, spec_.cancel_label, false, focus_ == kButtonCancel,
                     hovered_ == kButtonCancel);
    }
    paint_button(primary_rect_, spec_.primary_label, true, focus_ == kButtonPrimary,
                 hovered_ == kButtonPrimary);

    renderer_.End();
}

LRESULT CALLBACK Dialog::EditProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam,
                                  UINT_PTR subclass, DWORD_PTR ref) {
    (void)subclass;
    auto* self = reinterpret_cast<Dialog*>(ref);
    if (message == WM_KEYDOWN && self != nullptr) {
        switch (wparam) {
        case VK_RETURN:
            self->Submit();
            return 0;
        case VK_ESCAPE:
            self->Cancel();
            return 0;
        case VK_TAB:
            self->MoveFocus((GetKeyState(VK_SHIFT) & 0x8000) != 0 ? -1 : 1);
            return 0;
        default:
            break;
        }
    }
    if (message == WM_CHAR && (wparam == L'\r' || wparam == L'\n' || wparam == L'\t')) {
        return 0;
    }
    return DefSubclassProc(window, message, wparam, lparam);
}

LRESULT CALLBACK Dialog::WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    Dialog* self = reinterpret_cast<Dialog*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        self = static_cast<Dialog*>(create->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self != nullptr) {
        self->window_ = window;
        return self->HandleMessage(message, wparam, lparam);
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

LRESULT Dialog::HandleMessage(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        BeginPaint(window_, &paint);
        Paint();
        EndPaint(window_, &paint);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_CTLCOLOREDIT: {
        if (edit_brush_ == nullptr) {
            break;
        }
        HDC dc = reinterpret_cast<HDC>(wparam);
        SetTextColor(dc, to_gdi(theme_.text));
        SetBkColor(dc, to_gdi(theme_.content));
        return reinterpret_cast<LRESULT>(edit_brush_);
    }
    case WM_COMMAND:
        if (LOWORD(wparam) == kEditId && HIWORD(wparam) == EN_CHANGE) {
            if (!error_.empty()) {
                error_.clear();
                InvalidateRect(window_, nullptr, FALSE);
            }
        }
        return 0;
    case WM_MOUSEMOVE: {
        if (!open_) {
            break;
        }
        const float scale = Scale();
        const float x = static_cast<float>(static_cast<short>(LOWORD(lparam))) / scale;
        const float y = static_cast<float>(static_cast<short>(HIWORD(lparam))) / scale;
        const int hit = HitTest(x, y);
        if (hit != hovered_) {
            hovered_ = hit;
            InvalidateRect(window_, nullptr, FALSE);
        }
        TRACKMOUSEEVENT track{};
        track.cbSize = sizeof(track);
        track.dwFlags = TME_LEAVE;
        track.hwndTrack = window_;
        TrackMouseEvent(&track);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (hovered_ != 0) {
            hovered_ = 0;
            InvalidateRect(window_, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        if (!open_) {
            break;
        }
        const float scale = Scale();
        pressed_ = HitTest(static_cast<float>(static_cast<short>(LOWORD(lparam))) / scale,
                           static_cast<float>(static_cast<short>(HIWORD(lparam))) / scale);
        if (pressed_ != 0) {
            SetFocus(window_);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        if (!open_) {
            break;
        }
        const float scale = Scale();
        const int hit = HitTest(static_cast<float>(static_cast<short>(LOWORD(lparam))) / scale,
                                static_cast<float>(static_cast<short>(HIWORD(lparam))) / scale);
        const int pressed = pressed_;
        pressed_ = 0;
        if (hit != 0 && hit == pressed) {
            Activate(hit);
        }
        return 0;
    }
    case WM_KEYDOWN: {
        if (!open_) {
            break;
        }
        switch (wparam) {
        case VK_ESCAPE:
            Cancel();
            return 0;
        case VK_TAB:
            MoveFocus((GetKeyState(VK_SHIFT) & 0x8000) != 0 ? -1 : 1);
            return 0;
        case VK_RETURN:
        case VK_SPACE:
            if (focus_ == 0 && kind_ == DialogKind::Input) {
                Submit();
            } else if (focus_ != 0) {
                Activate(focus_);
            }
            return 0;
        case VK_LEFT:
            MoveChipFocus(-1);
            return 0;
        case VK_RIGHT:
            MoveChipFocus(1);
            return 0;
        default:
            break;
        }
        break;
    }
    case WM_DPICHANGED: {
        const auto* suggested = reinterpret_cast<const RECT*>(lparam);
        if (suggested != nullptr) {
            SetWindowPos(window_, nullptr, suggested->left, suggested->top,
                         suggested->right - suggested->left, suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(window_, message, wparam, lparam);
}

} // namespace ut::app
