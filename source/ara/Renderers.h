#pragma once

#include <JuceHeader.h>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace nst::ara
{
class DocumentController;

class PlaybackRenderer final : public juce::ARAPlaybackRenderer
{
public:
    PlaybackRenderer(ARA::PlugIn::DocumentController*, DocumentController&);
    ~PlaybackRenderer() override;
    void refreshSources();
    void prepareToPlay(double sampleRate, int maximumSamplesPerBlock, int numChannels,
                       juce::AudioProcessor::ProcessingPrecision, AlwaysNonRealtime) override;
    void releaseResources() override;
    bool processBlock(juce::AudioBuffer<float>&, juce::AudioProcessor::Realtime,
                      const juce::AudioPlayHead::PositionInfo&) noexcept override;
    bool renderAssignedRegions(juce::AudioBuffer<float>&, juce::AudioProcessor::Realtime,
                               const juce::AudioPlayHead::PositionInfo&) noexcept;
    std::vector<juce::ARAPlaybackRegion*> regions() const;
    using juce::ARAPlaybackRenderer::processBlock;

protected:
    void didAddPlaybackRegion(ARA::PlugIn::PlaybackRegion*) noexcept override { refreshSources(); }
    void didRemovePlaybackRegion(ARA::PlugIn::PlaybackRegion*) noexcept override { refreshSources(); }

private:
    DocumentController& owner;
    std::mutex readersLock;
    juce::TimeSliceThread readerThread { "NST ARA audio reader" };
    std::map<juce::ARAAudioSource*, std::unique_ptr<juce::BufferingAudioReader>> readers;
    std::vector<juce::ARAPlaybackRegion*> activeRegions;
    juce::AudioBuffer<float> scratch;
    double playbackRate = 44100.0;
    int maxBlock = 512;
};

class EditorRenderer final : public juce::ARAEditorRenderer
{
public:
    EditorRenderer(ARA::PlugIn::DocumentController*, DocumentController&);
    ~EditorRenderer() override;
    void refreshSources();
    void releaseResources() override;
    void prepareToPlay(double sampleRate, int maximumSamplesPerBlock, int numChannels,
                       juce::AudioProcessor::ProcessingPrecision, AlwaysNonRealtime) override;
    bool processBlock(juce::AudioBuffer<float>&, juce::AudioProcessor::Realtime,
                      const juce::AudioPlayHead::PositionInfo&) noexcept override;
    std::vector<juce::ARAPlaybackRegion*> regions() const;
    using juce::ARAEditorRenderer::processBlock;

protected:
    void didAddPlaybackRegion(ARA::PlugIn::PlaybackRegion*) noexcept override { refreshSources(); }
    void didRemovePlaybackRegion(ARA::PlugIn::PlaybackRegion*) noexcept override { refreshSources(); }
    void didAddRegionSequence(ARA::PlugIn::RegionSequence*) noexcept override { refreshSources(); }
    void didRemoveRegionSequence(ARA::PlugIn::RegionSequence*) noexcept override { refreshSources(); }

private:
    DocumentController& owner;
    std::mutex readersLock;
    juce::TimeSliceThread readerThread { "NST ARA preview reader" };
    std::map<juce::ARAAudioSource*, std::unique_ptr<juce::BufferingAudioReader>> readers;
    std::vector<juce::ARAPlaybackRegion*> activeRegions;
    juce::AudioBuffer<float> scratch;
    double playbackRate = 44100.0;
    int maxBlock = 512;
};
}
