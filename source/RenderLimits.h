#pragma once
#include <algorithm>
#include <cmath>

namespace nst
{
inline constexpr double minStrength = 0.1, maxStrength = 0.8;
inline constexpr int maxSteps = 16, maxSeed = 99'999;
inline double finiteClamp(double value, double low, double high, double fallback) noexcept
{
    return std::isfinite(value) ? std::clamp(value, low, high) : fallback;
}
}
