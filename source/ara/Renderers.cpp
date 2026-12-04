#include "ara/Renderers.h"
#include "ara/Document.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace nst::ara
{
namespace
{
template<typename Regions>
void updateReaders(const Regions& regions,
    std::map<juce::ARAAudioSource*, std::unique_ptr<juce::BufferingAudioReader>>& readers,
    juce::TimeSliceThread& thread, int capacity)
{
    std::set<juce::ARAAudioSource*> live;
    for (auto* region : regions)
        if (auto* source = region->getAudioModification()->getAudioSource())
        {
            live.insert(source);
            if (!readers.contains(source))
                readers.emplace(source, std::make_unique<juce::BufferingAudioReader>(
                    new juce::ARAAudioSourceReader(source), thread, capacity));
        }
    std::erase_if(readers, [&live](const auto& entry) { return !live.contains(entry.first); });
}

template<typename Regions>
bool renderRegions(juce::AudioBuffer<float>& output, juce::AudioProcessor::Realtime realtime,
    const juce::AudioPlayHead::PositionInfo& position, DocumentController& owner,
    const Regions& regions,
    std::map<juce::ARAAudioSource*, std::unique_ptr<juce::BufferingAudioReader>>& readers,
    juce::AudioBuffer<float>& scratch, double playbackRate) noexcept
{
    output.clear();
    if (! position.getIsPlaying() || playbackRate <= 0.0 || output.getNumChannels() < 1)
        return true;

    const auto centerMuted = owner.isCenterMuted();
    const auto centerSolo = owner.isCenterSolo();
    const auto centerSource = owner.getCenterSource();
    const auto centerGain = owner.getCenterGain();
    const auto blockStart = position.getTimeInSamples().orFallback(0);
    const auto blockEnd = blockStart + output.getNumSamples();
    for (auto* region : regions)
    {
        const auto playback = region->getSampleRange(playbackRate,
                                juce::ARAPlaybackRegion::IncludeHeadAndTail::no);
        const auto renderStart = std::max(blockStart, playback.getStart());
        const auto renderEnd = std::min(blockEnd, playback.getEnd());
        if (renderEnd <= renderStart || playback.isEmpty())
            continue;

        auto* source = region->getAudioModification()->getAudioSource();
        const auto rendered = owner.currentFor(region);
        const auto reader = readers.find(source);
        if (source == nullptr || reader == readers.end() || ! source->isSampleAccessEnabled()
            || source->getSampleCount() <= 0)
            continue;

        const auto sourceStart = region->getStartInAudioModificationSamples();
        const auto sourceEnd = region->getEndInAudioModificationSamples();
        const auto ratio = static_cast<double>(sourceEnd - sourceStart)
                         / static_cast<double>(playback.getLength());
        if (ratio <= 0.0)
            continue;

        const auto firstCoordinate = static_cast<double>(sourceStart)
            + static_cast<double>(renderStart - playback.getStart()) * ratio;
        const auto lastCoordinate = static_cast<double>(sourceStart)
            + static_cast<double>(renderEnd - 1 - playback.getStart()) * ratio;
        const auto readStart = juce::jlimit<juce::int64>(0, source->getSampleCount() - 1,
                                                        static_cast<juce::int64>(std::floor(firstCoordinate)));
        const auto readEnd = juce::jlimit<juce::int64>(0, source->getSampleCount(),
                                                      static_cast<juce::int64>(std::ceil(lastCoordinate)) + 2);
        const auto readCount = static_cast<int>(readEnd - readStart);
        reader->second->setReadTimeout(sourceReadTimeout(realtime));
        if (readCount <= 0 || readCount > scratch.getNumSamples()
            || ! reader->second->read(&scratch, 0, readCount, readStart, true, true))
            continue;

        const auto* left = scratch.getReadPointer(0);
        const auto* right = scratch.getReadPointer(1);
        const auto hasStereoSource = source->getChannelCount() > 1;
        for (auto sample = renderStart; sample < renderEnd; ++sample)
        {
            const auto coordinate = static_cast<double>(sourceStart)
                + static_cast<double>(sample - playback.getStart()) * ratio;
            const auto local = coordinate - static_cast<double>(readStart);
            const auto index = juce::jlimit(0, readCount - 1, static_cast<int>(local));
            const auto next = juce::jmin(index + 1, readCount - 1);
            const auto fraction = static_cast<float>(local - static_cast<double>(index));
            const auto sourceLeft = left[index] + fraction * (left[next] - left[index]);
            const auto sourceRight = hasStereoSource
                ? right[index] + fraction * (right[next] - right[index]) : sourceLeft;

            const auto [outputLeft, outputRight] = mixRenderedAudio(
                rendered && rendered->source == source ? rendered.get() : nullptr, coordinate,
                sourceLeft, sourceRight, centerMuted, centerSolo, centerSource, centerGain);

            const auto offset = static_cast<int>(sample - blockStart);
            output.addSample(0, offset, outputLeft);
            if (output.getNumChannels() > 1)
                output.addSample(1, offset, outputRight);
        }
    }
    return true;
}


}

PlaybackRenderer::PlaybackRenderer(ARA::PlugIn::DocumentController* controller,
                                   DocumentController& ownerIn)
    : juce::ARAPlaybackRenderer(controller), owner(ownerIn)
{
    readerThread.startThread(juce::Thread::Priority::high);
}

PlaybackRenderer::~PlaybackRenderer()
{
    releaseResources();
    readerThread.stopThread(3000);
}

void PlaybackRenderer::prepareToPlay(double sampleRate, int maximumSamplesPerBlock, int,
                                     juce::AudioProcessor::ProcessingPrecision, AlwaysNonRealtime)
{
    playbackRate = sampleRate;
    maxBlock = maximumSamplesPerBlock;
    scratch.setSize(2, juce::jmax(8192, maxBlock * 8 + 8));
    std::lock_guard guard(readersLock);
    readers.clear();
    activeRegions = regions();
    updateReaders(activeRegions, readers, readerThread,
        juce::jmax(4 * maxBlock, juce::roundToInt(2.0 * playbackRate)));
}

void PlaybackRenderer::releaseResources()
{
    std::lock_guard guard(readersLock);
    readers.clear();
    activeRegions.clear();
    scratch.setSize(0, 0);
}

void PlaybackRenderer::refreshSources()
{
    std::lock_guard guard(readersLock);
    activeRegions = regions();
    updateReaders(activeRegions, readers, readerThread,
        juce::jmax(4 * maxBlock, juce::roundToInt(2.0 * playbackRate)));
}

std::vector<juce::ARAPlaybackRegion*> PlaybackRenderer::regions() const
{
    const auto& regions = getPlaybackRegions();
    return { regions.begin(), regions.end() };
}

bool PlaybackRenderer::processBlock(juce::AudioBuffer<float>& output,
                                    juce::AudioProcessor::Realtime realtime,
                                    const juce::AudioPlayHead::PositionInfo& position) noexcept
{
    renderAssignedRegions(output, realtime, position);
    return true;
}

bool PlaybackRenderer::renderAssignedRegions(juce::AudioBuffer<float>& output,
                                             juce::AudioProcessor::Realtime realtime,
                                             const juce::AudioPlayHead::PositionInfo& position) noexcept
{
    const auto editGuard = owner.readForRendering(realtime);
    if (!editGuard.isLocked())
    {
        output.clear();
        return true;
    }

    auto readersGuard = lockRenderReaders(readersLock, realtime);
    if (!readersGuard.owns_lock())
    {
        output.clear();
        return true;
    }

    // Track FX can rely on the editor renderer when no playback regions are assigned.
    if (activeRegions.empty())
        return false;

    return renderRegions(output, realtime, position, owner, activeRegions, readers, scratch, playbackRate);
}

EditorRenderer::EditorRenderer(ARA::PlugIn::DocumentController* controller,
                               DocumentController& ownerIn)
    : juce::ARAEditorRenderer(controller), owner(ownerIn)
{
    readerThread.startThread(juce::Thread::Priority::high);
}

EditorRenderer::~EditorRenderer()
{
    releaseResources();
    readerThread.stopThread(3000);
}

void EditorRenderer::refreshSources()
{
    std::lock_guard guard(readersLock);
    activeRegions = regions();
    updateReaders(activeRegions, readers, readerThread,
        juce::jmax(4 * maxBlock, juce::roundToInt(2.0 * playbackRate)));
}

void EditorRenderer::prepareToPlay(double sampleRate, int maximumSamplesPerBlock, int,
                                   juce::AudioProcessor::ProcessingPrecision, AlwaysNonRealtime)
{
    playbackRate = sampleRate;
    maxBlock = maximumSamplesPerBlock;
    scratch.setSize(2, juce::jmax(8192, maxBlock * 8 + 8));
    refreshSources();
}

void EditorRenderer::releaseResources()
{
    std::lock_guard guard(readersLock);
    readers.clear();
    activeRegions.clear();
    scratch.setSize(0, 0);
}

bool EditorRenderer::processBlock(juce::AudioBuffer<float>& output,
                                    juce::AudioProcessor::Realtime realtime,
                                    const juce::AudioPlayHead::PositionInfo& position) noexcept
{
    const auto editGuard = owner.readForRendering(realtime);
    auto readersGuard = lockRenderReaders(readersLock, realtime);
    if (! editGuard.isLocked() || ! readersGuard.owns_lock())
    {
        output.clear();
        return true;
    }

    if (activeRegions.empty())
        return true;

    return renderRegions(output, realtime, position, owner, activeRegions, readers, scratch, playbackRate);
}

std::vector<juce::ARAPlaybackRegion*> EditorRenderer::regions() const
{
    std::set<juce::ARAPlaybackRegion*> unique;
    for (auto* region : getPlaybackRegions())
        unique.insert(region);
    for (auto* sequence : getRegionSequences())
        for (auto* region : sequence->getPlaybackRegions())
            unique.insert(region);
    return { unique.begin(), unique.end() };
}
}
