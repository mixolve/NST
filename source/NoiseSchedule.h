#pragma once
#include <cmath>
#include <stdexcept>
#include <vector>

namespace nst::native {
// Warp a normalized grid, then scale it to the audio-to-audio noise budget.
// Warping [strength, 0] and replacing only its first point can increase noise
// above strength on the second step, discarding more of the source than asked.
inline std::vector<float> pingpongSchedule(int steps, float strength) {
    if (steps < 1 || !std::isfinite(strength) || strength <= 0.f || strength > 1.f)
        throw std::invalid_argument("Invalid sampling schedule");
    std::vector<float> times(static_cast<size_t>(steps + 1));
    times.front() = strength;
    for (int i = 1; i < steps; ++i) {
        const float t = 1.f - static_cast<float>(i) / static_cast<float>(steps);
        times[static_cast<size_t>(i)] = strength / (1.f + std::exp(2.f - t * 8.2f));
    }
    times.back() = 0.f;
    return times;
}
}
