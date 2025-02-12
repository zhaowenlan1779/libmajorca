#pragma once

#include <algorithm>
#include <cstdint>

using int16 = std::int16_t;
using int32 = std::int32_t;
using uint8 = std::uint8_t;
using uint32 = std::uint32_t;

template <typename Container, typename T>
bool EraseSingle(Container& Array, const T& Val) {
    const auto It = std::find(Array.begin(), Array.end(), Val);
    if (It == Array.end()) {
        return false;
    }
    Array.erase(It);
    return true;
}

/// Textually concatenates two tokens. The double-expansion is required by the C preprocessor.
#define CONCAT2(x, y) DO_CONCAT2(x, y)
#define DO_CONCAT2(x, y) x##y

namespace detail {
template <typename Func>
struct ScopeExitHelper {
    explicit ScopeExitHelper(Func&& func) : func(std::move(func)) {}
    ~ScopeExitHelper() {
        func();
    }

    Func func;
};

template <typename Func>
ScopeExitHelper<Func> ScopeExit(Func&& func) {
    return ScopeExitHelper<Func>(std::forward<Func>(func));
}
} // namespace detail

/**
 * This macro allows you to conveniently specify a block of code that will run on scope exit. Handy
 * for doing ad-hoc clean-up tasks in a function with multiple returns.
 *
 * Example usage:
 * \code
 * const int saved_val = g_foo;
 * g_foo = 55;
 * SCOPE_EXIT({ g_foo = saved_val; });
 *
 * if (Bar()) {
 *     return 0;
 * } else {
 *     return 20;
 * }
 * \endcode
 */
#define SCOPE_EXIT(body)                                                                           \
    auto CONCAT2(scope_exit_helper_, __LINE__) = ::detail::ScopeExit([&]() body)
