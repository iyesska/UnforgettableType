#pragma once

#include "core/fonts/font_library.h"

#include <windows.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

namespace ut::core {

/// Runs font enumeration on a worker thread and delivers the newest library to the window.
class FontLoader {
public:
    FontLoader() = default;
    ~FontLoader();

    FontLoader(const FontLoader&) = delete;
    FontLoader& operator=(const FontLoader&) = delete;

    void Start(HWND window, UINT ready_message);
    void Stop();

    /// Replaces any pending request; the worker always builds the newest request.
    void Request(ScanRequest request, std::uint64_t generation);
    /// Moves the newest finished library out, if one has not been consumed yet.
    bool TakeResult(std::uint64_t& generation, FontLibrary& library);

private:
    void Run();

    HWND window_ = nullptr;
    UINT message_ = 0;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable changed_;
    /// Checked by the worker between files and folders. Set by Stop() and by a newer Request().
    std::atomic<bool> cancel_flag_{ false };
    bool stopping_ = false;
    bool has_pending_ = false;
    ScanRequest pending_;
    std::uint64_t pending_generation_ = 0;
    bool has_result_ = false;
    std::uint64_t result_generation_ = 0;
    FontLibrary result_;
};

} // namespace ut::core
