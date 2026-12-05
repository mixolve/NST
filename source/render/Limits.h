#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace nst
{
inline constexpr double minStrength = 0.1, maxStrength = 0.66;
inline constexpr double minCenterGainDb = -64.0, maxCenterGainDb = 64.0, defaultCenterGainDb = -6.0;
inline constexpr bool defaultCenterMode = true;
inline constexpr int maxSteps = 16, maxSeed = 99'999;
inline constexpr std::array splitChunkCounts { 2, 4, 8 };

inline constexpr bool isChunkCount(int count) noexcept
{
    return count == 1 || std::find(splitChunkCounts.begin(), splitChunkCounts.end(), count)
                             != splitChunkCounts.end();
}
inline float maxCenterGainLinear() noexcept
{
    return std::pow(10.0f, static_cast<float>(maxCenterGainDb) * 0.05f);
}

inline double finiteClamp(double value, double low, double high, double fallback) noexcept
{
    return std::isfinite(value) ? std::clamp(value, low, high) : fallback;
}
}
