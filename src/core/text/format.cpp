#include "core/text/format.h"

namespace ut::core {

std::wstring format_uint(std::uint64_t value) {
    return std::to_wstring(value);
}

std::wstring shorten_path_middle(std::wstring_view path, std::size_t max_length) {
    if (path.size() <= max_length) {
        return std::wstring(path);
    }
    if (max_length < 5) {
        return std::wstring(path.substr(0, max_length));
    }
    const std::wstring_view ellipsis = L"…";
    const std::size_t available = max_length - ellipsis.size();
    const std::size_t head = available / 3;
    const std::size_t tail = available - head;
    return std::wstring(path.substr(0, head)) + std::wstring(ellipsis) +
           std::wstring(path.substr(path.size() - tail));
}

std::wstring file_name_of(std::wstring_view path) {
    const std::size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring_view::npos) {
        return std::wstring(path);
    }
    return std::wstring(path.substr(slash + 1));
}

std::wstring strip_extension(std::wstring_view name) {
    const std::size_t dot = name.find_last_of(L'.');
    if (dot == std::wstring_view::npos || dot == 0) {
        return std::wstring(name);
    }
    return std::wstring(name.substr(0, dot));
}

} // namespace ut::core
