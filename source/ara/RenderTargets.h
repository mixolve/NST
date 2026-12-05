#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <string>
#include <vector>

namespace nst::ara
{
struct RenderTarget
{
    std::string sourceId;
    std::vector<std::string> modificationIds;
    juce::Range<juce::int64> range;
    juce::int64 sourceLength;
    double playbackStart;
};

inline void addRenderTarget(std::vector<RenderTarget>& targets, bool fullSource,
                            const std::string& sourceId, const std::string& modificationId,
                            juce::int64 sourceLength, juce::int64 itemStart, juce::int64 itemEnd,
                            double playbackStart)
{
    if (sourceLength <= 1)
        return;

    const juce::Range<juce::int64> sourceRange {0, sourceLength};
    const auto range = fullSource ? sourceRange
        : sourceRange.getIntersectionWith({itemStart, std::max(itemStart, itemEnd)});
    if (range.isEmpty())
        return;

    const auto found = std::find_if(targets.begin(), targets.end(), [&](const auto& target)
    {
        return target.sourceId == sourceId && (fullSource || target.modificationIds.front() == modificationId);
    });
    if (found == targets.end())
    {
        targets.push_back({sourceId, {modificationId}, range, sourceLength, playbackStart});
        return;
    }

    if (fullSource && std::find(found->modificationIds.begin(), found->modificationIds.end(), modificationId)
            == found->modificationIds.end())
        found->modificationIds.push_back(modificationId);

    found->range = found->range.getUnionWith(range);
    found->playbackStart = std::min(found->playbackStart, playbackStart);
}
}
