#pragma once

#include <JuceHeader.h>
#include "ara/ReadAccess.h"
#include "ara/Take.h"

#include <atomic>
#include <map>
#include <memory>

namespace nst::ara
{
class DocumentController final : public juce::ARADocumentControllerSpecialisation
{
public:
    using RenderedTakes = std::map<std::string, std::shared_ptr<const RenderedTake>>;
    using juce::ARADocumentControllerSpecialisation::ARADocumentControllerSpecialisation;
    void publish(std::shared_ptr<const RenderedTake> take, bool notifyHost = true);
    void notifyRenderResultsChanged();
    std::shared_ptr<const std::atomic<uint64_t>> getStateToken() const { return stateToken; }
    std::shared_ptr<const RenderedTake> currentFor(juce::ARAPlaybackRegion*) const;
    void setCenterOptions(bool muted, bool solo, int source, float gain, bool notifyHost) noexcept;
    bool isCenterMuted() const noexcept { return centerMuted.load(); }
    int getCenterSource() const noexcept { return centerSource.load(); }
    bool isCenterSolo() const noexcept { return centerSolo.load(); }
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
}
