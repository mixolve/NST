#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace nst::ara
{
struct RenderedTake
{
    juce::ARAAudioSource* source = nullptr;
    juce::ARAAudioModification* modification = nullptr;
    juce::String sourceId, modificationId;
    juce::int64 sourceStart = 0, sourceEnd = 0;
    double sourceRate = 44100.0, renderedRate = 44100.0;
    bool dualMode = false;
    std::vector<float> left, right;
};

inline float centerSample(float left, float right, int source) noexcept
{
    switch (source)
    {
        case 0: return left;
        case 1: return right;
        case 2: return 0.5f * (left + right);
        case 3: return 0.5f * (left - right);
        default: return 0.0f;
    }
}

inline float sampleAt(const std::vector<float>& samples, double position) noexcept
{
    if (!std::isfinite(position) || position < 0.0 || position >= static_cast<double>(samples.size()))
        return 0.0f;
    const auto index = static_cast<size_t>(position);
    const auto next = std::min(index + 1, samples.size() - 1);
    const auto fraction = static_cast<float>(position - static_cast<double>(index));
    return samples[index] + fraction * (samples[next] - samples[index]);
}

inline std::pair<float, float> mixRenderedAudio(const RenderedTake* take, double coordinate,
    float left, float right, bool muted, bool solo, int centerSource, float centerGain) noexcept
{
    const auto center = muted ? 0.0f : centerGain * centerSample(left, right, centerSource);
    if (solo) return { center, center };
    if (take == nullptr || coordinate < static_cast<double>(take->sourceStart)
        || coordinate >= static_cast<double>(take->sourceEnd)) return { left, right };
    const auto position = (coordinate - static_cast<double>(take->sourceStart))
        * take->renderedRate / take->sourceRate;
    if (take->dualMode)
        return { center + sampleAt(take->left, position), center + sampleAt(take->right, position) };
    if (position >= 0.0 && position < static_cast<double>(take->right.size()))
        right = sampleAt(take->right, position);
    return { left, right };
}
}
