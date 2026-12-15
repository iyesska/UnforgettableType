#include "app/main_window_internal.h"

#include "app/app_resources.h"
#include "core/fonts/font_files.h"
#include "core/storage/settings.h"
#include "core/text/format.h"
#include "core/text/localization.h"
#include "core/text/utf8.h"
#include "platform/windows/system_theme.h"
#include "platform/windows/win32_error.h"
#include "ui/theme/theme.h"

#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace ut::app {

using namespace detail;

namespace {

constexpr wchar_t kWindowClass[] = L"UnforgettableTypeWindow";
constexpr wchar_t kWindowTitle[] = L"Unforgettable Type";

void register_gdi_fonts_once() {
    static bool registered = false;
    if (registered) {
        return;
    }
    registered = true;
    constexpr WORD kFontIds[] = { IDR_FONT_REGULAR, IDR_FONT_MEDIUM, IDR_FONT_SEMIBOLD,
                                  IDR_FONT_BOLD, IDR_FONT_EXTRABOLD };
    HMODULE module = GetModuleHandleW(nullptr);
    for (const WORD id : kFontIds) {
        HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(id), RT_RCDATA);
        if (resource == nullptr) {
            continue;
        }
        HGLOBAL loaded = LoadResource(module, resource);
        if (loaded == nullptr) {
            continue;
        }
        void* data = LockResource(loaded);
        const DWORD size = SizeofResource(module, resource);
        if (data != nullptr && size != 0) {
            DWORD installed = 0;
            AddFontMemResourceEx(data, size, nullptr, &installed);
        }
    }
}

} // namespace

MainWindow::MainWindow() = default;

MainWindow::~MainWindow() {
    font_loader_.Stop();
    if (action_thread_.joinable()) {
        action_thread_.join();
    }
    dialog_.Shutdown();
    renderer_.Shutdown();
    if (window_ != nullptr && IsWindow(window_) != FALSE) {
        DestroyWindow(window_);
    }
    window_ = nullptr;
}

bool MainWindow::Create(HINSTANCE instance, StartupOptions options, int show_command,
                        std::wstring& error) {
    instance_ = instance;
    options_ = std::move(options);
    settings_path_ = core::default_settings_path();
    settings_ = core::load_settings(settings_path_);
    favorites_.clear();
    for (const std::wstring& favorite : settings_.favorites) {
        favorites_.insert(favorite);
    }

    if (options_.force_dark) {
        theme_override_ = core::ThemeMode::Dark;
    } else if (options_.force_light) {
        theme_override_ = core::ThemeMode::Light;
    }
    if (options_.force_english) {
        language_override_ = core::Language::English;
    } else if (options_.force_spanish) {
        language_override_ = core::Language::Spanish;
    }
    core::set_language(EffectiveLanguage());

    for (const std::wstring& raw : options_.paths) {
        const std::wstring path = core::canonical_path(core::trim(raw));
        if (path.empty()) {
            continue;
        }
        const DWORD attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            continue;
        }
        if ((attributes & FILE_ATTRIBUTE_DIRECTORY) == 0 && !core::is_font_file_path(path)) {
            continue;
        }
        bool exists = false;
        for (const std::wstring& existing : settings_.loose_sources) {
            if (core::same_path(existing, path)) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            settings_.loose_sources.push_back(path);
        }
    }

    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_DBLCLKS;
    window_class.lpfnWndProc = &MainWindow::WindowProc;
    window_class.hInstance = instance_;
    window_class.hIcon = LoadIconW(instance_, MAKEINTRESOURCEW(IDI_UNFORGETTABLETYPE_ICON));
    window_class.hIconSm = window_class.hIcon;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.lpszClassName = kWindowClass;
    if (RegisterClassExW(&window_class) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        error = core::tr(L"The window class could not be registered ({}).",
                         { platform::format_win32_error(GetLastError()) });
        return false;
    }

    const bool screenshot_run = !options_.screenshot_path.empty();
    const UINT system_dpi = GetDpiForSystem();
    const float scale = static_cast<float>(system_dpi) / 96.0f;
    RECT work_area{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work_area, 0);
    const int work_width = std::max(1L, work_area.right - work_area.left);
    const int work_height = std::max(1L, work_area.bottom - work_area.top);
    const int min_width = static_cast<int>(ui::kMinWindowWidth);
    const int min_height = static_cast<int>(ui::kMinWindowHeight);

    int width_dip = (!screenshot_run && settings_.window_width > 0) ? settings_.window_width : 1240;
    int height_dip =
        (!screenshot_run && settings_.window_height > 0) ? settings_.window_height : 800;
    const int max_width_dip =
        std::max(min_width, static_cast<int>(static_cast<float>(work_width) / scale) - 32);
    const int max_height_dip =
        std::max(min_height, static_cast<int>(static_cast<float>(work_height) / scale) - 32);
    width_dip = std::clamp(width_dip, min_width, max_width_dip);
    height_dip = std::clamp(height_dip, min_height, max_height_dip);

    const int window_width = std::max(320, MulDiv(width_dip, static_cast<int>(system_dpi), 96));
    const int window_height = std::max(240, MulDiv(height_dip, static_cast<int>(system_dpi), 96));
    int window_x = work_area.left + std::max(0, (work_width - window_width) / 2);
    int window_y = work_area.top + std::max(0, (work_height - window_height) / 2);
    if (!screenshot_run && settings_.has_window_position) {
        RECT target{ settings_.window_x, settings_.window_y, settings_.window_x + window_width,
                     settings_.window_y + window_height };
        HMONITOR monitor = MonitorFromRect(&target, MONITOR_DEFAULTTONULL);
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (monitor != nullptr && GetMonitorInfoW(monitor, &info) != FALSE) {
            window_x = std::clamp(
                settings_.window_x, static_cast<int>(info.rcWork.left),
                std::max(static_cast<int>(info.rcWork.left),
                         static_cast<int>(info.rcWork.right) - window_width));
            window_y = std::clamp(
                settings_.window_y, static_cast<int>(info.rcWork.top),
                std::max(static_cast<int>(info.rcWork.top),
                         static_cast<int>(info.rcWork.bottom) - window_height));
        }
    }

    constexpr DWORD kWindowStyle = WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX |
                                   WS_SYSMENU | WS_CLIPCHILDREN;
    window_ = CreateWindowExW(WS_EX_APPWINDOW, kWindowClass, kWindowTitle, kWindowStyle, window_x,
                              window_y, window_width, window_height, nullptr, nullptr, instance_,
                              this);
    if (window_ == nullptr) {
        error = core::tr(L"The main window could not be created ({}).",
                         { platform::format_win32_error(GetLastError()) });
        return false;
    }

    if (!Initialize(error)) {
        DestroyWindow(window_);
        window_ = nullptr;
        return false;
    }

    if (!screenshot_run && settings_.maximized) {
        ShowWindow(window_, SW_SHOWMAXIMIZED);
    } else {
        ShowWindow(window_, show_command == SW_SHOWDEFAULT ? SW_SHOWNORMAL : show_command);
    }
    UpdateWindow(window_);

    if (screenshot_run) {
        screenshot_pending_ = true;
        SetTimer(window_, kScreenshotTimer,
                 static_cast<UINT>(std::max(120, options_.screenshot_delay_ms)), nullptr);
    }
    return true;
}

bool MainWindow::Initialize(std::wstring& error) {
    if (!renderer_.Initialize(window_, error)) {
        return false;
    }
    initialized_ = true;
    register_gdi_fonts_once();
    if (!dialog_.Initialize(instance_, window_, error)) {
        return false;
    }
    title_bar_.SetCallbacks({
        [this] { ShowWindow(window_, SW_MINIMIZE); },
        [this] { ShowWindow(window_, IsZoomed(window_) != FALSE ? SW_RESTORE : SW_MAXIMIZE); },
        [this] { PostMessageW(window_, WM_CLOSE, 0, 0); },
    });
    DragAcceptFiles(window_, TRUE);
    ApplyLanguage();
    ApplyTheme();
    font_loader_.Start(window_, kFontsReadyMessage);
    StartFontScan();
    return true;
}

int MainWindow::Run() {
    MSG message{};
    int result = 0;
    while ((result = GetMessageW(&message, nullptr, 0, 0)) != 0) {
        if (result == -1) {
            return 1;
        }
        if ((message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN) &&
            message.hwnd == window_ && OnKeyDown(message.wParam)) {
            continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}

bool MainWindow::OnKeyDown(WPARAM key) {
    if (window_ == nullptr || dialog_.open()) {
        return false;
    }
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    if (alt) {
        return false;
    }

    if (key == VK_TAB) {
        const FocusArea order[] = { FocusArea::Search, FocusArea::List, FocusArea::Detail };
        int current = 0;
        for (int index = 0; index < 3; ++index) {
            if (order[index] == focus_) {
                current = index;
                break;
            }
        }
        const int next = ((current + (shift ? -1 : 1)) % 3 + 3) % 3;
        if (order[next] == FocusArea::Search) {
            FocusSearch();
        } else {
            SetFocusArea(order[next]);
        }
        return true;
    }

    if (key == VK_ESCAPE) {
        if (focus_ == FocusArea::Search) {
            if (!search_query_.empty()) {
                SetSearchQuery(L"", 0);
            } else {
                SetFocusArea(FocusArea::List);
            }
        } else if (focus_ == FocusArea::Detail) {
            SetFocusArea(FocusArea::List);
        } else if (!search_query_.empty()) {
            SetSearchQuery(L"", 0);
        } else if (filter_ != Filter::All) {
            SetFilter(Filter::All);
        }
        return true;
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
        if (key == 'C') {
            if (focus_ != FocusArea::Search) {
                CopyCss();
            }
            return true;
        }
        if (key == 'D') {
            ToggleFavorite();
            return true;
        }
        if (key == 'I') {
            if (show_install_button_ || show_uninstall_button_) {
                RunAction(Action::Install);
            }
            return true;
        }
        if (key == 'V' && focus_ == FocusArea::Search) {
            PasteIntoSearch();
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
        return false;
    }

    if (key == VK_F5) {
        RunAction(Action::Refresh);
        return true;
    }

    const auto reset_caret = [&] {
        caret_visible_ = true;
        caret_last_tick_ = GetTickCount();
        SetTimer(window_, kCaretTimer, kCaretBlinkMs, nullptr);
        InvalidateAll();
    };

    if (focus_ == FocusArea::Search) {
        const int length = static_cast<int>(search_query_.size());
        switch (key) {
        case VK_LEFT:
            if (search_caret_ > 0) {
                --search_caret_;
            }
            reset_caret();
            return true;
        case VK_RIGHT:
            if (search_caret_ < length) {
                ++search_caret_;
            }
            reset_caret();
            return true;
        case VK_HOME:
            search_caret_ = 0;
            reset_caret();
            return true;
        case VK_END:
            search_caret_ = length;
            reset_caret();
            return true;
        case VK_BACK:
            if (search_caret_ > 0 && !search_query_.empty()) {
                const int position = std::clamp(search_caret_, 1, length);
                std::wstring next = search_query_;
                next.erase(next.begin() + (position - 1));
                SetSearchQuery(std::move(next), position - 1);
            }
            reset_caret();
            return true;
        case VK_DELETE:
            if (search_caret_ < length) {
                const int position = std::clamp(search_caret_, 0, length - 1);
                std::wstring next = search_query_;
                next.erase(next.begin() + position);
                SetSearchQuery(std::move(next), position);
            }
            reset_caret();
            return true;
        case VK_RETURN:
        case VK_UP:
        case VK_DOWN:
            if (!visible_.empty()) {
                SetFocusArea(FocusArea::List);
            }
            return true;
        default:
            return false;
        }
    }

    if (key == VK_UP) {
        MoveSelection(-1);
        return true;
    }
    if (key == VK_DOWN) {
        MoveSelection(1);
        return true;
    }
    if (key == VK_PRIOR) {
        MoveSelection(-8);
        return true;
    }
    if (key == VK_NEXT) {
        MoveSelection(8);
        return true;
    }
    if (key == VK_HOME) {
        if (!visible_.empty()) {
            SetFocusArea(FocusArea::List);
            SelectVisible(0, false, true);
        }
        return true;
    }
    if (key == VK_END) {
        if (!visible_.empty()) {
            SetFocusArea(FocusArea::List);
            SelectVisible(static_cast<int>(visible_.size()) - 1, false, true);
        }
        return true;
    }
    if (key == VK_LEFT) {
        CycleVariant(-1);
        return true;
    }
    if (key == VK_RIGHT) {
        CycleVariant(1);
        return true;
    }
    if (key == VK_OEM_2) {
        FocusSearch();
        return true;
    }
    if (key == VK_SPACE) {
        ToggleFavorite();
        return true;
    }
    if (key == VK_RETURN) {
        if (show_install_button_ || show_uninstall_button_) {
            RunAction(Action::Install);
        }
        return true;
    }
    if (key == VK_F2) {
        EditSampleText();
        return true;
    }
    if (key == VK_OEM_PLUS || key == VK_ADD) {
        SetSpecimenSize(settings_.specimen_size + 4);
        return true;
    }
    if (key == VK_OEM_MINUS || key == VK_SUBTRACT) {
        SetSpecimenSize(settings_.specimen_size - 4);
        return true;
    }
    return false;
}

void MainWindow::OnChar(WPARAM character) {
    if (focus_ != FocusArea::Search || dialog_.open()) {
        return;
    }
    if (character < 32 || character == 127) {
        return;
    }
    if (search_query_.size() >= static_cast<std::size_t>(kSearchMaxLength)) {
        return;
    }
    const std::size_t position = static_cast<std::size_t>(
        std::clamp(search_caret_, 0, static_cast<int>(search_query_.size())));
    std::wstring next = search_query_;
    next.insert(next.begin() + static_cast<std::ptrdiff_t>(position),
                static_cast<wchar_t>(character));
    SetSearchQuery(std::move(next), static_cast<int>(position + 1));
}

LRESULT CALLBACK MainWindow::WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    MainWindow* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        self = static_cast<MainWindow*>(create->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self != nullptr) {
            self->window_ = window;
        }
    }
    if (self != nullptr) {
        return self->HandleMessage(message, wparam, lparam);
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

LRESULT MainWindow::HandleMessage(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_NCCALCSIZE:
        if (wparam != FALSE) {
            auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(lparam);
            if (params == nullptr) {
                return 0;
            }
            if (IsZoomed(window_) != FALSE) {
                MONITORINFO monitor{};
                monitor.cbSize = sizeof(monitor);
                if (GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST),
                                    &monitor) != FALSE) {
                    params->rgrc[0] = monitor.rcWork;
                }
            }
            return 0;
        }
        return DefWindowProcW(window_, message, wparam, lparam);

    case WM_NCHITTEST: {
        POINT screen{ GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        RECT window_rect{};
        GetWindowRect(window_, &window_rect);
        const UINT dpi = GetDpiForWindow(window_);
        const int frame = std::max(
            4, GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) +
                   GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi));
        const int width = window_rect.right - window_rect.left;
        const int height = window_rect.bottom - window_rect.top;
        const int x = screen.x - window_rect.left;
        const int y = screen.y - window_rect.top;
        const bool left = x < frame;
        const bool right = x >= width - frame;
        const bool top = y < frame;
        const bool bottom = y >= height - frame;
        if (IsZoomed(window_) == FALSE) {
            if (top && left) {
                return HTTOPLEFT;
            }
            if (top && right) {
                return HTTOPRIGHT;
            }
            if (bottom && left) {
                return HTBOTTOMLEFT;
            }
            if (bottom && right) {
                return HTBOTTOMRIGHT;
            }
            if (left) {
                return HTLEFT;
            }
            if (right) {
                return HTRIGHT;
            }
            if (top) {
                return HTTOP;
            }
            if (bottom) {
                return HTBOTTOM;
            }
        }
        POINT client = screen;
        ScreenToClient(window_, &client);
        const float scale = DipScale();
        const D2D1_POINT_2F point = D2D1::Point2F(static_cast<float>(client.x) / scale,
                                                   static_cast<float>(client.y) / scale);
        if (ui::contains(title_bar_.maximize_rect(), point.x, point.y)) {
            return HTMAXBUTTON;
        }
        if (title_bar_.IsCaptionPoint(point.x, point.y)) {
            return HTCAPTION;
        }
        return HTCLIENT;
    }

    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (wparam == HTMAXBUTTON) {
            ShowWindow(window_, IsZoomed(window_) != FALSE ? SW_RESTORE : SW_MAXIMIZE);
            return 0;
        }
        return DefWindowProcW(window_, message, wparam, lparam);

    case WM_NCRBUTTONUP:
        if (wparam == HTCAPTION) {
            HMENU menu = GetSystemMenu(window_, FALSE);
            if (menu != nullptr) {
                const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                                   GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam), 0,
                                                   window_, nullptr);
                if (command != 0) {
                    PostMessageW(window_, WM_SYSCOMMAND, static_cast<WPARAM>(command), 0);
                }
            }
            return 0;
        }
        return DefWindowProcW(window_, message, wparam, lparam);

    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lparam);
        UINT dpi = GetDpiForWindow(window_);
        if (dpi == 0) {
            dpi = 96;
        }
        info->ptMinTrackSize.x = MulDiv(static_cast<int>(ui::kMinWindowWidth), static_cast<int>(dpi), 96);
        info->ptMinTrackSize.y = MulDiv(static_cast<int>(ui::kMinWindowHeight), static_cast<int>(dpi), 96);
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        if (GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &monitor) !=
            FALSE) {
            info->ptMaxPosition.x = monitor.rcWork.left - monitor.rcMonitor.left;
            info->ptMaxPosition.y = monitor.rcWork.top - monitor.rcMonitor.top;
            info->ptMaxSize.x = monitor.rcWork.right - monitor.rcWork.left;
            info->ptMaxSize.y = monitor.rcWork.bottom - monitor.rcWork.top;
        }
        return 0;
    }

    case WM_SIZE:
        if (wparam != SIZE_MINIMIZED && initialized_) {
            UINT dpi = GetDpiForWindow(window_);
            if (dpi == 0) {
                dpi = 96;
            }
            renderer_.Resize(LOWORD(lparam), HIWORD(lparam), static_cast<float>(dpi));
            Layout();
        }
        return 0;

    case WM_DPICHANGED: {
        const auto* suggested = reinterpret_cast<const RECT*>(lparam);
        if (suggested != nullptr) {
            SetWindowPos(window_, nullptr, suggested->left, suggested->top,
                         suggested->right - suggested->left, suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT paint{};
        BeginPaint(window_, &paint);
        if (initialized_) {
            Paint();
        }
        EndPaint(window_, &paint);
        return 0;
    }

    case WM_ACTIVATE:
        active_ = LOWORD(wparam) != WA_INACTIVE;
        if (!active_) {
            title_bar_.OnMouseLeave();
            hovered_sidebar_ = -1;
            pressed_sidebar_ = -1;
            hovered_row_ = -1;
            hovered_chip_ = -1;
            hovered_action_ = Action::None;
            pressed_action_ = Action::None;
            hovered_specimen_ = false;
            hovered_header_star_ = false;
            hovered_search_clear_ = false;
            pressed_search_clear_ = false;
            hovered_list_scrollbar_ = false;
            hovered_detail_scrollbar_ = false;
            slider_hovered_ = false;
            mouse_tracking_ = false;
        }
        InvalidateAll();
        return 0;

    case WM_SETTINGCHANGE: {
        const bool high_contrast_changed =
            platform::system_uses_high_contrast() != theme_.high_contrast;
        const wchar_t* area =
            lparam >= 0x10000 ? reinterpret_cast<const wchar_t*>(lparam) : nullptr;
        const bool theme_area = area == nullptr || wcscmp(area, L"ImmersiveColorSet") == 0;
        if (high_contrast_changed ||
            (EffectiveTheme() == core::ThemeMode::System && theme_area)) {
            ApplyTheme();
        }
        if (EffectiveLanguage() == core::Language::System) {
            ApplyLanguage();
        }
        return 0;
    }

    case WM_CHAR:
        OnChar(wparam);
        return 0;

    case WM_THEMECHANGED:
        ApplyTheme();
        return 0;

    case WM_DROPFILES: {
        HDROP drop = reinterpret_cast<HDROP>(wparam);
        std::vector<std::wstring> paths;
        const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        for (UINT index = 0; index < count; ++index) {
            const UINT length = DragQueryFileW(drop, index, nullptr, 0);
            std::wstring path(static_cast<std::size_t>(length) + 1, L'\0');
            DragQueryFileW(drop, index, path.data(), length + 1);
            path.resize(length);
            if (!path.empty()) {
                paths.push_back(std::move(path));
            }
        }
        DragFinish(drop);
        if (!dialog_.open()) {
            AddSources(paths);
        }
        return 0;
    }

    case WM_MOUSEMOVE: {
        if (!mouse_tracking_) {
            TRACKMOUSEEVENT track{};
            track.cbSize = sizeof(track);
            track.dwFlags = TME_LEAVE;
            track.hwndTrack = window_;
            TrackMouseEvent(&track);
            mouse_tracking_ = true;
        }
        const D2D1_POINT_2F point = ClientToDip(lparam);
        bool changed = title_bar_.OnMouseMove(point.x, point.y);
        if (drag_ == DragKind::ListScroll || drag_ == DragKind::DetailScroll) {
            UpdateScrollbarDrag(point);
            return 0;
        }
        if (drag_ == DragKind::Slider) {
            UpdateSliderDrag(point);
            return 0;
        }

        const auto set_bool = [&](bool& field, bool value) {
            if (field != value) {
                field = value;
                changed = true;
            }
        };
        const auto set_int = [&](int& field, int value) {
            if (field != value) {
                field = value;
                changed = true;
            }
        };
        const auto set_action = [&](Action& field, Action value) {
            if (field != value) {
                field = value;
                changed = true;
            }
        };

        set_int(hovered_sidebar_, SidebarHitTest(point.x, point.y));
        set_bool(hovered_search_clear_,
                 !search_query_.empty() && ui::contains(search_clear_rect_, point));
        const bool in_detail = CurrentFamily() != nullptr && ui::contains(detail_rect_, point);
        set_bool(hovered_specimen_,
                 in_detail && ui::contains(DetailToWindow(specimen_icon_rect_), point));
        set_bool(hovered_header_star_,
                 in_detail && ui::contains(DetailToWindow(header_star_rect_), point));
        set_int(hovered_row_, RowHitTest(point.x, point.y));
        set_int(hovered_chip_, ChipHitTest(point.x, point.y));
        Action hovered = ButtonHitTest(point.x, point.y);
        if (ui::contains(sample_button_rect_, point)) {
            hovered = Action::SampleText;
        } else if (ui::contains(settings_button_rect_, point)) {
            hovered = Action::Settings;
        }
        set_action(hovered_action_, hovered);
        set_bool(slider_hovered_, in_detail && ui::contains(SliderHitRect(), point));
        set_bool(hovered_list_scrollbar_,
                 ui::contains(list_rect_, point) && MaxListScroll() > 0 &&
                     PointInScrollbar(list_rect_, point.x, point.y));
        set_bool(hovered_detail_scrollbar_,
                 ui::contains(detail_rect_, point) && MaxDetailScroll() > 0 &&
                     PointInScrollbar(detail_rect_, point.x, point.y));
        if (changed) {
            InvalidateAll();
        }
        return 0;
    }

    case WM_MOUSELEAVE:
        mouse_tracking_ = false;
        title_bar_.OnMouseLeave();
        hovered_sidebar_ = -1;
        hovered_row_ = -1;
        hovered_chip_ = -1;
        hovered_action_ = Action::None;
        hovered_specimen_ = false;
        hovered_header_star_ = false;
        hovered_search_clear_ = false;
        hovered_list_scrollbar_ = false;
        hovered_detail_scrollbar_ = false;
        slider_hovered_ = false;
        InvalidateAll();
        return 0;

    case WM_CAPTURECHANGED:
        if (drag_ != DragKind::None) {
            drag_ = DragKind::None;
            InvalidateAll();
        }
        return 0;

    case WM_SETCURSOR:
        if (LOWORD(lparam) == HTCLIENT) {
            POINT screen{};
            GetCursorPos(&screen);
            ScreenToClient(window_, &screen);
            const float scale = DipScale();
            const D2D1_POINT_2F point = D2D1::Point2F(static_cast<float>(screen.x) / scale,
                                                       static_cast<float>(screen.y) / scale);
            const bool hand = drag_ != DragKind::None || hovered_sidebar_ >= 0 ||
                              hovered_row_ >= 0 || hovered_chip_ >= 0 ||
                              hovered_action_ != Action::None || hovered_specimen_ ||
                              hovered_header_star_ || hovered_search_clear_ ||
                              hovered_list_scrollbar_ || hovered_detail_scrollbar_ ||
                              slider_hovered_ || title_bar_.IsButtonPoint(point.x, point.y) ||
                              ui::contains(search_rect_, point);
            SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;

    case WM_LBUTTONDOWN: {
        SetFocus(window_);
        if (dialog_.open()) {
            return 0;
        }
        const D2D1_POINT_2F point = ClientToDip(lparam);
        const auto begin_scroll_drag = [&](bool is_list) {
            const D2D1_RECT_F viewport = is_list ? list_rect_ : detail_rect_;
            const float content_height = is_list ? static_cast<float>(ListContentHeight())
                                                 : static_cast<float>(detail_content_height_);
            const int max_scroll = is_list ? MaxListScroll() : MaxDetailScroll();
            int next = is_list ? list_scroll_ : detail_scroll_;
            const ScrollMetrics metrics = scroll_metrics(viewport, content_height, next);
            if (!metrics.active) {
                return;
            }
            const float travel = std::max(1.0f, metrics.track_height - metrics.thumb_height);
            if (!(point.y >= metrics.thumb.top && point.y <= metrics.thumb.bottom)) {
                const float ratio = std::clamp(
                    (point.y - metrics.track_top - metrics.thumb_height * 0.5f) / travel, 0.0f, 1.0f);
                next = std::clamp(static_cast<int>(std::lround(ratio * metrics.max_scroll)), 0,
                                  max_scroll);
            }
            if (is_list) {
                list_scroll_ = next;
            } else {
                detail_scroll_ = next;
            }
            drag_start_y_ = point.y;
            drag_start_scroll_ = next;
            drag_ = is_list ? DragKind::ListScroll : DragKind::DetailScroll;
            SetCapture(window_);
            InvalidateAll();
        };

        if (title_bar_.OnMouseDown(point.x, point.y)) {
            InvalidateAll();
            return 0;
        }
        pressed_search_clear_ = false;
        pressed_sidebar_ = -1;
        pressed_action_ = Action::None;

        if (ui::contains(search_rect_, point)) {
            if (!search_query_.empty() && ui::contains(search_clear_rect_, point)) {
                pressed_search_clear_ = true;
                InvalidateAll();
                return 0;
            }
            SetFocusArea(FocusArea::Search);
            const D2D1_RECT_F text_rect = search_text_rect(search_rect_, !search_query_.empty());
            const float available = ui::rect_width(text_rect);
            const int old_caret =
                std::clamp(search_caret_, 0, static_cast<int>(search_query_.size()));
            const float offset = search_scroll_offset(renderer_, search_query_, old_caret, available);
            const float local = point.x - text_rect.left + offset;
            int best = 0;
            float best_distance = 1.0e9f;
            for (int index = 0; index <= static_cast<int>(search_query_.size()); ++index) {
                const float distance =
                    std::fabs(search_caret_pixel(renderer_, search_query_, index) - local);
                if (distance < best_distance) {
                    best_distance = distance;
                    best = index;
                }
            }
            search_caret_ = best;
            caret_visible_ = true;
            caret_last_tick_ = GetTickCount();
            SetTimer(window_, kCaretTimer, kCaretBlinkMs, nullptr);
            InvalidateAll();
            return 0;
        }
        if (ui::contains(sample_button_rect_, point)) {
            pressed_action_ = Action::SampleText;
            InvalidateAll();
            return 0;
        }
        if (ui::contains(settings_button_rect_, point)) {
            pressed_action_ = Action::Settings;
            InvalidateAll();
            return 0;
        }
        const int sidebar = SidebarHitTest(point.x, point.y);
        if (sidebar >= 0) {
            pressed_sidebar_ = sidebar;
            InvalidateAll();
            return 0;
        }
        if (ui::contains(list_rect_, point) && MaxListScroll() > 0 &&
            PointInScrollbar(list_rect_, point.x, point.y)) {
            begin_scroll_drag(true);
            return 0;
        }
        const int row = RowHitTest(point.x, point.y);
        if (row >= 0) {
            ActivateRow(row);
            return 0;
        }
        if (ui::contains(detail_rect_, point)) {
            if (MaxDetailScroll() > 0 && PointInScrollbar(detail_rect_, point.x, point.y)) {
                begin_scroll_drag(false);
                return 0;
            }
            if (CurrentFamily() != nullptr) {
                if (ui::contains(DetailToWindow(header_star_rect_), point)) {
                    ToggleFavorite();
                    return 0;
                }
                if (ui::contains(DetailToWindow(specimen_icon_rect_), point)) {
                    EditSampleText();
                    return 0;
                }
                const int chip = ChipHitTest(point.x, point.y);
                if (chip >= 0) {
                    variant_index_ = chip;
                    SetFocusArea(FocusArea::Detail);
                    BuildDetailLayout();
                    InvalidateAll();
                    return 0;
                }
                if (ui::contains(SliderHitRect(), point)) {
                    SetFocusArea(FocusArea::Detail);
                    drag_ = DragKind::Slider;
                    SetCapture(window_);
                    UpdateSliderDrag(point);
                    return 0;
                }
            }
            SetFocusArea(FocusArea::Detail);
            return 0;
        }
        const Action action = ButtonHitTest(point.x, point.y);
        if (action != Action::None) {
            pressed_action_ = action;
            InvalidateAll();
            return 0;
        }
        if (ui::contains(list_rect_, point)) {
            SetFocusArea(FocusArea::List);
        }
        return 0;
    }

    case WM_LBUTTONUP: {
        const D2D1_POINT_2F point = ClientToDip(lparam);
        if (drag_ != DragKind::None) {
            const DragKind finished = drag_;
            drag_ = DragKind::None;
            ReleaseCapture();
            if (finished == DragKind::Slider) {
                SaveSettings();
            }
            InvalidateAll();
            return 0;
        }
        if (title_bar_.OnMouseUp(point.x, point.y)) {
            InvalidateAll();
            return 0;
        }
        bool changed = false;
        if (pressed_search_clear_) {
            pressed_search_clear_ = false;
            if (ui::contains(search_clear_rect_, point)) {
                SetSearchQuery(L"", 0);
                SetFocusArea(FocusArea::Search);
            }
            changed = true;
        }
        if (pressed_sidebar_ >= 0) {
            const int index = pressed_sidebar_;
            pressed_sidebar_ = -1;
            if (static_cast<std::size_t>(index) < sidebar_items_.size()) {
                const SidebarItem item = sidebar_items_[static_cast<std::size_t>(index)];
                if (ui::contains(item.rect, point)) {
                    if (item.action) {
                        RunAction(static_cast<Action>(item.index));
                    } else {
                        SetFilter(static_cast<Filter>(item.index));
                    }
                }
            }
            changed = true;
        }
        if (pressed_action_ != Action::None) {
            const Action action = pressed_action_;
            pressed_action_ = Action::None;
            bool trigger = false;
            switch (action) {
            case Action::SampleText:
                trigger = ui::contains(sample_button_rect_, point);
                break;
            case Action::Settings:
                trigger = ui::contains(settings_button_rect_, point);
                break;
            case Action::Install:
                trigger = (show_install_button_ || show_uninstall_button_) &&
                          ui::contains(install_button_rect_, point);
                break;
            case Action::CopyCss:
                trigger = ui::contains(copy_button_rect_, point);
                break;
            case Action::Favorite:
                trigger = ui::contains(favorite_button_rect_, point);
                break;
            case Action::Reveal:
                trigger = ui::contains(reveal_button_rect_, point);
                break;
            default:
                break;
            }
            if (trigger) {
                RunAction(action);
            }
            changed = true;
        }
        if (changed) {
            InvalidateAll();
        }
        return 0;
    }

    case WM_LBUTTONDBLCLK: {
        if (dialog_.open()) {
            return 0;
        }
        const D2D1_POINT_2F point = ClientToDip(lparam);
        if (CurrentFamily() != nullptr && ui::contains(detail_rect_, point) &&
            ui::contains(DetailToWindow(specimen_rect_), point)) {
            EditSampleText();
        }
        return 0;
    }

    case WM_MOUSEWHEEL: {
        if (dialog_.open()) {
            return 0;
        }
        POINT screen{ GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        ScreenToClient(window_, &screen);
        const float scale = DipScale();
        const D2D1_POINT_2F point = D2D1::Point2F(static_cast<float>(screen.x) / scale,
                                                   static_cast<float>(screen.y) / scale);
        const int delta = GET_WHEEL_DELTA_WPARAM(wparam);
        const int steps = delta / WHEEL_DELTA;
        if (steps == 0) {
            return 0;
        }
        if (ui::contains(list_rect_, point.x, point.y)) {
            ScrollListBy(-steps * static_cast<int>(ui::kListScrollStep));
        } else if (ui::contains(detail_rect_, point.x, point.y)) {
            ScrollDetailBy(-steps * static_cast<int>(kDetailScrollStep));
        }
        return 0;
    }

    case WM_TIMER:
        if (wparam == kCaretTimer) {
            if (focus_ == FocusArea::Search) {
                caret_visible_ = !caret_visible_;
                caret_last_tick_ = GetTickCount();
                InvalidateRect(window_, nullptr, FALSE);
            } else {
                KillTimer(window_, kCaretTimer);
            }
        } else if (wparam == kStatusTimer) {
            KillTimer(window_, kStatusTimer);
            status_message_.clear();
            InvalidateAll();
        } else if (wparam == kScreenshotTimer) {
            KillTimer(window_, kScreenshotTimer);
            FinishScreenshot();
        }
        return 0;

    case kFontsReadyMessage:
        OnFontsReady();
        return 0;

    case kActionDoneMessage:
        OnActionDone();
        return 0;

    case WM_CLOSE:
        if (options_.screenshot_path.empty()) {
            SaveSettings();
        }
        font_loader_.Stop();
        if (action_thread_.joinable()) {
            action_thread_.join();
        }
        if (dialog_.open()) {
            dialog_.Close();
        }
        if (window_ != nullptr) {
            DestroyWindow(window_);
            window_ = nullptr;
        }
        return 0;

    case WM_DESTROY:
        font_loader_.Stop();
        if (action_thread_.joinable()) {
            action_thread_.join();
        }
        KillTimer(window_, kCaretTimer);
        KillTimer(window_, kStatusTimer);
        KillTimer(window_, kScreenshotTimer);
        PostQuitMessage(0);
        return 0;

    default:
        break;
    }
    return DefWindowProcW(window_, message, wparam, lparam);
}

} // namespace ut::app
