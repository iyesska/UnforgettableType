#include "app/main_window.h"

#include "core/text/localization.h"
#include "core/text/utf8.h"

#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>

#include <string>
#include <string_view>
#include <utility>

namespace {

constexpr wchar_t kAppUserModelId[] = L"iyesska.UnforgettableType";

void show_message(const std::wstring& title, const std::wstring& text, UINT flags) {
    MessageBoxW(nullptr, text.c_str(), title.c_str(), flags);
}

std::wstring usage_text() {
    return L"Unforgettable Type\n\n"
           L"Usage: UnforgettableType.exe [options] [font file or folder ...]\n\n"
           L"  --screenshot <path>       Save a window screenshot and exit\n"
           L"  --screenshot-delay <ms>   Wait before taking the screenshot (default 1200)\n"
           L"  --dark                    Use the dark theme for this launch\n"
           L"  --light                   Use the light theme for this launch\n"
           L"  --english                 Use English for this launch\n"
           L"  --spanish                 Use Spanish for this launch\n"
           L"  --select <family>         Select a font family once the library is ready\n"
           L"  --help                    Show this message\n"
           L"  --version                 Show the version\n";
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show_command) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    SetCurrentProcessExplicitAppUserModelID(kAppUserModelId);

    const HRESULT com_result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    ut::app::StartupOptions options;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool show_usage = false;
    bool show_version = false;
    std::wstring parse_error;

    for (int index = 1; argv != nullptr && index < argc; ++index) {
        const std::wstring_view argument(argv[index]);
        if (argument == L"--help" || argument == L"-h" || argument == L"/?") {
            show_usage = true;
        } else if (argument == L"--version" || argument == L"-v") {
            show_version = true;
        } else if (argument == L"--dark") {
            options.force_dark = true;
        } else if (argument == L"--light") {
            options.force_light = true;
        } else if (argument == L"--english") {
            options.force_english = true;
        } else if (argument == L"--spanish") {
            options.force_spanish = true;
        } else if (argument == L"--screenshot") {
            if (index + 1 >= argc) {
                parse_error = L"--screenshot needs a file path.";
            } else {
                options.screenshot_path = argv[++index];
            }
        } else if (argument == L"--screenshot-delay") {
            if (index + 1 >= argc) {
                parse_error = L"--screenshot-delay needs a number of milliseconds.";
            } else {
                options.screenshot_delay_ms = _wtoi(argv[++index]);
                if (options.screenshot_delay_ms < 120) {
                    options.screenshot_delay_ms = 120;
                }
            }
        } else if (argument == L"--select") {
            if (index + 1 >= argc) {
                parse_error = L"--select needs a font family name.";
            } else {
                options.select_family = argv[++index];
            }
        } else if (!argument.empty() && argument.front() == L'-') {
            parse_error = L"Unknown option: " + std::wstring(argument);
        } else {
            options.paths.emplace_back(argument);
        }
    }

    int exit_code = 0;
    if (argv != nullptr) {
        LocalFree(argv);
    }

    if (!parse_error.empty()) {
        show_message(L"Unforgettable Type", parse_error + L"\n\n" + usage_text(),
                     MB_OK | MB_ICONWARNING);
        exit_code = 2;
    } else if (show_usage) {
        show_message(L"Unforgettable Type", usage_text(), MB_OK | MB_ICONINFORMATION);
    } else if (show_version) {
        show_message(L"Unforgettable Type", L"Unforgettable Type " UT_VERSION,
                     MB_OK | MB_ICONINFORMATION);
    } else {
        ut::app::MainWindow window;
        std::wstring error;
        if (!window.Create(instance, std::move(options), show_command, error)) {
            show_message(ut::core::tr(L"Unforgettable Type could not start."), error,
                         MB_OK | MB_ICONERROR);
            exit_code = 1;
        } else {
            exit_code = window.Run();
        }
    }

    if (SUCCEEDED(com_result)) {
        CoUninitialize();
    }
    return exit_code;
}
