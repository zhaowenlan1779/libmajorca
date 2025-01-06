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
