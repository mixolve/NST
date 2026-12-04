#include "ara/Document.h"
#include "ara/Archive.h"
#include "ara/Renderers.h"
#include "render/Limits.h"

#include <algorithm>
#include <cmath>

namespace nst::ara
{
namespace
{
class CheckedArchiveOutput final : public juce::OutputStream
{
public:
    explicit CheckedArchiveOutput(juce::OutputStream& destination) : target(destination) {}
    juce::int64 getPosition() override { return target.getPosition(); }
    bool setPosition(juce::int64 position) override
    {
        const auto success = target.setPosition(position);
        failed = failed || !success;
        return success;
    }
    bool write(const void* data, size_t size) override
    {
        const auto success = target.write(data, size);
        failed = failed || !success;
        return success;
    }
    void flush() override { target.flush(); }
    bool failed = false;
private:
    juce::OutputStream& target;
};
}

void DocumentController::publish(std::shared_ptr<const RenderedTake> take, bool notifyHost)
{
    if (take == nullptr)
        std::atomic_store(&rendered, std::shared_ptr<const RenderedTakes>{});
    else if (take->modification != nullptr && take->modificationId.isNotEmpty())
    {
        const auto previous = std::atomic_load(&rendered);
        auto updated = std::make_shared<RenderedTakes>(previous != nullptr
            ? *previous : RenderedTakes{});
        (*updated)[take->modificationId.toStdString()] = std::move(take);
        std::atomic_store(&rendered, std::shared_ptr<const RenderedTakes>(std::move(updated)));
    }
    if (notifyHost)
        notifyRenderResultsChanged();
}

void DocumentController::notifyRenderResultsChanged()
{
    notifyRenderedSignalChanged();
    if (auto* updates = getDocumentController()->getHostModelUpdateController())
        updates->notifyDocumentDataChanged();
}

void DocumentController::notifyRenderedSignalChanged() noexcept
{
    for (auto* source : getDocument()->getAudioSources())
        for (auto* modification : source->getAudioModifications())
        {
            modification->notifyContentChanged(ARA::ContentUpdateScopes::samplesAreAffected(), true);
            for (auto* region : modification->getPlaybackRegions())
                region->notifyContentChanged(ARA::ContentUpdateScopes::samplesAreAffected(), true);
        }
}

std::shared_ptr<const RenderedTake> DocumentController::currentFor(
    juce::ARAPlaybackRegion* region) const
{
    if (region == nullptr)
        return {};
    auto* modification = region->getAudioModification();
    if (modification == nullptr)
        return {};
    const auto snapshot = std::atomic_load(&rendered);
    if (snapshot == nullptr)
        return {};
    const auto found = snapshot->find(modification->getPersistentID());
    if (found == snapshot->end() || found->second->modification != modification)
        return {};
    return found->second;
}

void DocumentController::setCenterOptions(bool muted, bool solo, int source, float gain,
                                          bool notifyHost) noexcept
{
    const auto limitedSource = juce::jlimit(0, 3, source);
    const auto limitedGain = juce::jlimit(0.0f, maxCenterGainLinear(), gain);
    const auto muteChanged = centerMuted.exchange(muted) != muted;
    const auto soloChanged = centerSolo.exchange(solo) != solo;
    const auto sourceChanged = centerSource.exchange(limitedSource) != limitedSource;
    const auto gainChanged = std::abs(centerGain.exchange(limitedGain) - limitedGain) > 1.0e-6f;
    if (notifyHost && (muteChanged || soloChanged || sourceChanged || gainChanged))
        if (auto* updates = getDocumentController()->getHostModelUpdateController())
            updates->notifyDocumentDataChanged();
}

juce::ARAAudioModification* DocumentController::doCreateAudioModification(
    juce::ARAAudioSource* source, ARA::ARAAudioModificationHostRef hostRef,
    const juce::ARAAudioModification* original)
{
    auto* modification = juce::ARADocumentControllerSpecialisation::doCreateAudioModification(source, hostRef, original);
    const auto snapshot = std::atomic_load(&rendered);
    if (original != nullptr && snapshot != nullptr)
        if (const auto found = snapshot->find(original->getPersistentID());
            found != snapshot->end() && found->second->modification == original)
            pendingClones.emplace(modification, found->second);
    return modification;
}

void DocumentController::didUpdateAudioModificationProperties(juce::ARAAudioModification* modification)
{
    const auto found = pendingClones.find(modification);
    if (found == pendingClones.end()) return;
    // ARA assigns the clone's persistent ID after doCreateAudioModification returns.
    auto take = std::make_shared<RenderedTake>(*found->second);
    pendingClones.erase(found);
    take->modification = modification;
    take->modificationId = juce::String::fromUTF8(modification->getPersistentID().c_str());
    publish(std::move(take), false);
}

void DocumentController::willBeginEditing(juce::ARADocument*) { editLock.enterWrite(); }
void DocumentController::didEndEditing(juce::ARADocument*)
{
    for (auto* renderer : getDocumentController()->getEditorRenderers<EditorRenderer>())
        renderer->refreshSources();
    for (auto* renderer : getDocumentController()->getPlaybackRenderers<PlaybackRenderer>())
        renderer->refreshSources();
    const auto snapshot = std::atomic_load(&rendered);
    if (snapshot != nullptr)
    {
        auto live = std::make_shared<RenderedTakes>();
        for (auto* source : getDocument()->getAudioSources())
            for (auto* modification : source->getAudioModifications())
            {
                const auto found = snapshot->find(modification->getPersistentID());
                if (found != snapshot->end() && found->second->modification == modification)
                    live->emplace(found->first, found->second);
            }
        if (live->size() != snapshot->size())
            std::atomic_store(&rendered, std::shared_ptr<const RenderedTakes>(std::move(live)));
    }
    editLock.exitWrite();
}

juce::ARAPlaybackRenderer* DocumentController::doCreatePlaybackRenderer() noexcept
{
    return new PlaybackRenderer(getDocumentController(), *this);
}

juce::ARAEditorRenderer* DocumentController::doCreateEditorRenderer() noexcept
{
    return new EditorRenderer(getDocumentController(), *this);
}

bool DocumentController::doRestoreObjectsFromStream(juce::ARAInputStream& input,
                  const juce::ARARestoreObjectsFilter* filter) noexcept
{
    if (input.getTotalLength() == 0)
        return true;

    juce::GZIPDecompressorInputStream compressed(input);
    RenderArchive archive;
    if (!readRenderArchive(compressed, archive) || input.failed()) return false;
    const auto previous = std::atomic_load(&rendered);
    auto updated = std::make_shared<RenderedTakes>(filter != nullptr && previous != nullptr
        ? *previous : RenderedTakes{});
    if (filter != nullptr && previous != nullptr)
        for (const auto& [id, take] : *previous)
            if (auto* modification = filter->getAudioModificationToRestoreStateWithID<juce::ARAAudioModification>(id.c_str()))
                updated->erase(modification->getPersistentID());
    for (const auto& stored : archive.takes)
    {
        auto take = std::make_shared<RenderedTake>(*stored);
        if (filter != nullptr)
            take->modification = filter->getAudioModificationToRestoreStateWithID<juce::ARAAudioModification>(
                take->modificationId.toRawUTF8());
        else
            for (auto* source : getDocument()->getAudioSources())
                for (auto* modification : source->getAudioModifications())
                    if (juce::String::fromUTF8(modification->getPersistentID().c_str()) == take->modificationId)
                        take->modification = modification;
        if (take->modification == nullptr) continue;
        take->source = take->modification->getAudioSource();
        if (take->source == nullptr || take->source->getSampleCount() < take->sourceEnd
            || std::abs(take->source->getSampleRate() - take->sourceRate) > 1.0e-6) continue;
        take->sourceId = juce::String::fromUTF8(take->source->getPersistentID().c_str());
        take->modificationId = juce::String::fromUTF8(take->modification->getPersistentID().c_str());
        (*updated)[take->modificationId.toStdString()] = std::move(take);
    }
    if (filter == nullptr || filter->shouldRestoreDocumentData())
    {
        setCenterOptions(archive.muted, archive.solo, archive.centerSource, archive.centerGain, false);
    }
    std::atomic_store(&rendered, std::shared_ptr<const RenderedTakes>(std::move(updated)));
    stateToken->fetch_add(1, std::memory_order_release);
    return true;
}

bool DocumentController::doStoreObjectsToStream(juce::ARAOutputStream& output,
                  const juce::ARAStoreObjectsFilter* filter) noexcept
{
    RenderArchive archive;
    archive.muted = isCenterMuted();
    archive.solo = isCenterSolo();
    archive.centerSource = getCenterSource();
    archive.centerGain = getCenterGain();
    const auto snapshot = std::atomic_load(&rendered);
    if (snapshot != nullptr)
        for (auto* source : getDocument()->getAudioSources())
            for (auto* modification : source->getAudioModifications())
            {
                const auto found = snapshot->find(modification->getPersistentID());
                const auto selected = filter == nullptr
                    || std::find(filter->getAudioModificationsToStore().begin(),
                                 filter->getAudioModificationsToStore().end(), modification)
                        != filter->getAudioModificationsToStore().end();
                if (selected && found != snapshot->end() && found->second->modification == modification)
                    archive.takes.push_back(found->second);
            }
    CheckedArchiveOutput checked(output);
    juce::GZIPCompressorOutputStream compressed(checked, 3);
    const auto success = writeRenderArchive(compressed, archive);
    // Compression can defer host writes until flush(), which has no return value.
    compressed.flush();
    return success && !checked.failed;
}

DocumentController* controllerFor(juce::ARAPlaybackRegion* region) noexcept
{
    return region == nullptr ? nullptr
        : juce::ARADocumentControllerSpecialisation::getSpecialisedDocumentController<DocumentController>(
              region->getDocumentController());
}
}

const ARA::ARAFactory* JUCE_CALLTYPE createARAFactory()
{
    return juce::ARADocumentControllerSpecialisation::createARAFactory<nst::ara::DocumentController>();
}
