#pragma once

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string_view>

namespace qt {

inline constexpr std::size_t kCacheLineSize = 64;

__extension__ using Int128  = __int128;
__extension__ using UInt128 = unsigned __int128;

#define QT_LIKELY(x)   __builtin_expect(!!(x), 1)
#define QT_UNLIKELY(x) __builtin_expect(!!(x), 0)
#define QT_FORCE_INLINE __attribute__((always_inline)) inline
#define QT_NOINLINE     __attribute__((noinline))

template <std::size_t N>
inline std::size_t copy_cstr(char (&dst)[N], std::string_view src) noexcept {
    static_assert(N > 0, "Destination buffer must be non-empty");
    const std::size_t n = std::min(src.size(), N - 1);
    if (n > 0) {
        std::memcpy(dst, src.data(), n);
    }
    dst[n] = '\0';
    return n;
}

template <std::size_t N>
inline std::size_t copy_cstr(char (&dst)[N], const char* src) noexcept {
    if (!src) {
        dst[0] = '\0';
        return 0;
    }
    return copy_cstr(dst, std::string_view(src));
}

}  // namespace qt
