#pragma once

#include <JuceHeader.h>
#include "AudioReadAccess.h"
#include "RenderedAudio.h"


#include <atomic>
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
    bool hasPlaybackRegions() const noexcept { return ! getPlaybackRegions().empty(); }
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

class DocumentController final : public juce::ARADocumentControllerSpecialisation
{
public:
    using RenderedTakes = std::map<std::string, std::shared_ptr<const RenderedTake>>;
    using juce::ARADocumentControllerSpecialisation::ARADocumentControllerSpecialisation;
    void publish(std::shared_ptr<const RenderedTake> take, bool notifyHost = true);
    void notifyRenderResultsChanged();
    std::shared_ptr<const std::atomic<uint64_t>> getStateToken() const { return stateToken; }
    std::shared_ptr<const RenderedTake> currentFor(juce::ARAPlaybackRegion*) const;
    void setCenterMuted(bool muted, bool notifyHost = true) noexcept;
    bool isCenterMuted() const noexcept { return centerMuted.load(); }
    void setCenterSource(int source, bool notifyHost = true) noexcept;
    int getCenterSource() const noexcept { return centerSource.load(); }
    void setCenterSolo(bool solo, bool notifyHost = true) noexcept;
    bool isCenterSolo() const noexcept { return centerSolo.load(); }
    void setCenterGain(float gain, bool notifyHost = true) noexcept;
    float getCenterGain() const noexcept { return centerGain.load(); }
    RenderReadGuard readForRendering(juce::AudioProcessor::Realtime realtime)
    { return RenderReadGuard(editLock, realtime); }

protected:
    juce::ARAAudioModification* doCreateAudioModification(juce::ARAAudioSource*,
        ARA::ARAAudioModificationHostRef, const juce::ARAAudioModification*) override;
    void didUpdateAudioModificationProperties(juce::ARAAudioModification*) override;
    void willBeginEditing(juce::ARADocument*) override;
    void didEndEditing(juce::ARADocument*) override;
    juce::ARAPlaybackRenderer* doCreatePlaybackRenderer() noexcept override;
    juce::ARAEditorRenderer* doCreateEditorRenderer() noexcept override;
    bool doRestoreObjectsFromStream(juce::ARAInputStream&,
                                    const juce::ARARestoreObjectsFilter*) noexcept override;
    bool doStoreObjectsToStream(juce::ARAOutputStream&,
                                const juce::ARAStoreObjectsFilter*) noexcept override;

private:
    void notifyRenderedSignalChanged() noexcept;
    juce::ReadWriteLock editLock;
    std::shared_ptr<const RenderedTakes> rendered;
    std::atomic<bool> centerMuted { false };
    std::atomic<bool> centerSolo { false };
    std::atomic<int> centerSource { 2 };
    std::atomic<float> centerGain { 0.5f };
    std::map<juce::ARAAudioModification*, std::shared_ptr<const RenderedTake>> pendingClones;
    std::shared_ptr<std::atomic<uint64_t>> stateToken = std::make_shared<std::atomic<uint64_t>>(0);
};

DocumentController* controllerFor(juce::ARAPlaybackRegion*) noexcept;
} // namespace nst::ara

