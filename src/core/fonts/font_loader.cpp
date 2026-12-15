#include "core/fonts/font_loader.h"

#include <utility>

namespace ut::core {

FontLoader::~FontLoader() {
    Stop();
}

void FontLoader::Start(HWND window, UINT ready_message) {
    Stop();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        window_ = window;
        message_ = ready_message;
        stopping_ = false;
        cancel_flag_.store(false);
        has_pending_ = false;
        has_result_ = false;
    }
    thread_ = std::thread(&FontLoader::Run, this);
}

void FontLoader::Stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
        cancel_flag_.store(true);
    }
    changed_.notify_all();
    if (thread_.joinable()) {
        thread_.join();
    }
    std::lock_guard<std::mutex> lock(mutex_);
    has_pending_ = false;
    has_result_ = false;
    window_ = nullptr;
    message_ = 0;
}

void FontLoader::Request(ScanRequest request, std::uint64_t generation) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pending_ = std::move(request);
        pending_generation_ = generation;
        has_pending_ = true;
        // The newest request wins: ask the worker to abandon whatever it is scanning now.
        cancel_flag_.store(true);
    }
    changed_.notify_one();
}

bool FontLoader::TakeResult(std::uint64_t& generation, FontLibrary& library) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!has_result_) {
        return false;
    }
    generation = result_generation_;
    library = std::move(result_);
    result_ = FontLibrary{};
    has_result_ = false;
    return true;
}

void FontLoader::Run() {
    for (;;) {
        ScanRequest request;
        std::uint64_t generation = 0;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            changed_.wait(lock, [this] { return stopping_ || has_pending_; });
            if (stopping_) {
                return;
            }
            request = std::move(pending_);
            pending_ = ScanRequest{};
            generation = pending_generation_;
            has_pending_ = false;
            cancel_flag_.store(false);
        }

        FontLibrary library = build_font_library(
            request, [this] { return cancel_flag_.load(); });

        HWND window = nullptr;
        UINT message = 0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stopping_) {
                return;
            }
            if (cancel_flag_.load()) {
                // Superseded by a newer request; drop this partial result and scan the newest.
                continue;
            }
            result_ = std::move(library);
            result_generation_ = generation;
            has_result_ = true;
            window = window_;
            message = message_;
        }
        if (window != nullptr && message != 0) {
            PostMessageW(window, message, 0, 0);
        }
    }
}

} // namespace ut::core
