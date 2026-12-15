#pragma once

#include "ui/rendering/renderer.h"
#include "ui/theme/theme.h"

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

namespace ut::app {

enum class DialogKind {
    Message,
    Confirm,
    Input,
    Settings,
};

struct DialogSpec {
    DialogKind kind = DialogKind::Message;
    std::wstring title;
    std::wstring message;
    std::wstring footnote;
    std::wstring primary_label;
    std::wstring cancel_label;
    std::wstring initial_text;
    std::wstring hint;
    bool destructive = false;
    int theme_choice = 0;
    int language_choice = 0;
};

struct DialogResult {
    bool confirmed = false;
    std::wstring text;
    int theme_choice = 0;
    int language_choice = 0;
};

/// Borderless modal dialog rendered with Direct2D. One window covers messages, confirmation,
/// single-line input and the appearance/language settings sheet.
class Dialog {
public:
    using Handler = std::function<void(const DialogResult&)>;

    Dialog() = default;
    ~Dialog();

    Dialog(const Dialog&) = delete;
    Dialog& operator=(const Dialog&) = delete;

    bool Initialize(HINSTANCE instance, HWND owner, std::wstring& error);
    void Shutdown();
    void SetTheme(const ui::Theme& theme);

    void Show(const DialogSpec& spec, Handler handler);
    void Close();

    [[nodiscard]] bool open() const noexcept;

private:
    struct ChoiceChip {
        int group = 0; // 0 = theme, 1 = language
        int value = 0;
        int id = 0; // 10 + index
        std::wstring label;
        D2D1_RECT_F rect{};
    };

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    static LRESULT CALLBACK EditProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam,
                                     UINT_PTR subclass, DWORD_PTR ref);
    LRESULT HandleMessage(UINT message, WPARAM wparam, LPARAM lparam);

    void Layout();
    void Paint();
    void PositionWindow();
    void UpdateEditBounds();
    void Submit();
    void Cancel();
    void Activate(int id);
    void MoveFocus(int delta);
    void MoveChipFocus(int delta);
    void FocusControl(int id);
    [[nodiscard]] int HitTest(float x, float y) const;
    [[nodiscard]] float Scale() const;
    [[nodiscard]] float ButtonWidth(const std::wstring& label, float minimum) const;
    [[nodiscard]] std::wstring CurrentEditText() const;
    [[nodiscard]] std::vector<int> FocusOrder() const;

    HWND window_ = nullptr;
    HWND owner_ = nullptr;
    HWND edit_ = nullptr;
    HINSTANCE instance_ = nullptr;
    HFONT edit_font_ = nullptr;
    HBRUSH edit_brush_ = nullptr;
    ui::Renderer renderer_;
    ui::Theme theme_ = ui::make_theme(true);
    DialogSpec spec_;
    DialogKind kind_ = DialogKind::Message;
    bool open_ = false;
    bool edit_created_ = false;
    int focus_ = 0;
    int hovered_ = 0;
    int pressed_ = 0;
    int theme_choice_ = 0;
    int language_choice_ = 0;
    std::wstring error_;
    D2D1_RECT_F message_rect_{};
    D2D1_RECT_F footnote_rect_{};
    D2D1_RECT_F field_rect_{};
    D2D1_RECT_F hint_rect_{};
    D2D1_RECT_F cancel_rect_{};
    D2D1_RECT_F primary_rect_{};
    D2D1_RECT_F theme_label_rect_{};
    D2D1_RECT_F language_label_rect_{};
    std::vector<ChoiceChip> chips_;
    float width_dip_ = 440.0f;
    float height_dip_ = 176.0f;
    Handler handler_;
};

} // namespace ut::app
