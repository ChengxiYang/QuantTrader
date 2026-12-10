#pragma once

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>

namespace qt {

template <std::size_t N>
struct FixedString {
    static_assert(N > 0, "FixedString capacity must be > 0");
    char buf[N]{};

    constexpr FixedString() noexcept = default;

    explicit FixedString(std::string_view sv) noexcept { assign(sv); }
    explicit FixedString(const char* s) noexcept { assign(s ? std::string_view(s) : std::string_view{}); }

    void assign(std::string_view sv) noexcept {
        const std::size_t n = std::min(sv.size(), N - 1);
        if (n > 0) {
            std::memcpy(buf, sv.data(), n);
        }
        buf[n] = '\0';
        if (n + 1 < N) {
            std::memset(buf + n + 1, 0, N - n - 1);
        }
    }

    const char* c_str() const noexcept { return buf; }
    std::string_view view() const noexcept { return std::string_view(buf, ::strnlen(buf, N)); }
    std::string str() const { return std::string(view()); }
    bool empty() const noexcept { return buf[0] == '\0'; }
    void clear() noexcept { buf[0] = '\0'; }

    bool operator==(const FixedString& rhs) const noexcept { return view() == rhs.view(); }
    bool operator!=(const FixedString& rhs) const noexcept { return !(*this == rhs); }
    bool operator==(std::string_view sv) const noexcept { return view() == sv; }
    bool operator!=(std::string_view sv) const noexcept { return view() != sv; }
};

}  // namespace qt
