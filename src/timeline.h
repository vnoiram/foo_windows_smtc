#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace windows_smtc {
inline constexpr std::int64_t ticks_per_second = 10000000;

inline std::int64_t seconds_to_ticks(double seconds) noexcept {
    constexpr double upper_bound = 100.0 * 365 * 24 * 60 * 60;
    if (!std::isfinite(seconds) || seconds <= 0) return 0;
    return std::llround(std::min(seconds, upper_bound) * ticks_per_second);
}

struct timeline {
    std::int64_t duration;
    std::int64_t position;
};

inline timeline make_timeline(double duration, double position) noexcept {
    const auto end = seconds_to_ticks(duration);
    return {end, std::min(end, seconds_to_ticks(position))};
}
}
