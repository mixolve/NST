#include "AraDocument.h"
#include "RenderArchive.h"
#include "RenderLimits.h"


#include <algorithm>
#include <cmath>
#include <set>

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
        for (auto sample = renderStart; sample < renderEnd; ++sample)
        {
            const auto coordinate = static_cast<double>(sourceStart)
                + static_cast<double>(sample - playback.getStart()) * ratio;
            const auto local = coordinate - static_cast<double>(readStart);
            const auto index = juce::jlimit(0, readCount - 1, static_cast<int>(local));
            const auto next = juce::jmin(index + 1, readCount - 1);
            const auto fraction = static_cast<float>(local - static_cast<double>(index));
            const auto sourceLeft = left[index] + fraction * (left[next] - left[index]);
            auto sourceRight = source->getChannelCount() > 1
                ? right[index] + fraction * (right[next] - right[index]) : sourceLeft;

            const auto [outputLeft, outputRight] = mixRenderedAudio(
                rendered && rendered->source == source ? rendered.get() : nullptr, coordinate,
                sourceLeft, sourceRight, owner.isCenterMuted(), owner.isCenterSolo(),
                owner.getCenterSource(), owner.getCenterGain());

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
    updateReaders(getPlaybackRegions(), readers, readerThread,
        juce::jmax(4 * maxBlock, juce::roundToInt(2.0 * playbackRate)));
}

void PlaybackRenderer::releaseResources()
{
    std::lock_guard guard(readersLock);
    readers.clear();
    scratch.setSize(0, 0);
}

void PlaybackRenderer::refreshSources()
{
    std::lock_guard guard(readersLock);
    updateReaders(getPlaybackRegions(), readers, readerThread,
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
    // Track FX may have an editor renderer but no dedicated playback regions.
    // In that case the host's incoming audio must reach the editor renderer.
    if (getPlaybackRegions().empty())
        return true;

    const auto editGuard = owner.readForRendering(realtime);
    auto readersGuard = lockRenderReaders(readersLock, realtime);
    if (! editGuard.isLocked() || ! readersGuard.owns_lock())
    {
        output.clear();
        return true;
    }

    return renderRegions(output, realtime, position, owner, getPlaybackRegions(), readers, scratch, playbackRate);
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

void DocumentController::setCenterMuted(bool muted, bool notifyHost) noexcept
{
    if (centerMuted.exchange(muted) != muted && notifyHost)
    {
        if (auto* updates = getDocumentController()->getHostModelUpdateController())
            updates->notifyDocumentDataChanged();
    }
}

void DocumentController::setCenterSource(int source, bool notifyHost) noexcept
{
    const auto limited = juce::jlimit(0, 3, source);
    if (centerSource.exchange(limited) != limited && notifyHost)
    {
        if (auto* updates = getDocumentController()->getHostModelUpdateController())
            updates->notifyDocumentDataChanged();
    }
}

void DocumentController::setCenterSolo(bool solo, bool notifyHost) noexcept
{
    if (centerSolo.exchange(solo) != solo && notifyHost)
    {
        if (auto* updates = getDocumentController()->getHostModelUpdateController())
            updates->notifyDocumentDataChanged();
    }
}

void DocumentController::setCenterGain(float gain, bool notifyHost) noexcept
{
    const auto limited = juce::jlimit(0.0f, maxCenterGainLinear(), gain);
    if (std::abs(centerGain.exchange(limited) - limited) > 1.0e-6f && notifyHost)
    {
        if (auto* updates = getDocumentController()->getHostModelUpdateController())
            updates->notifyDocumentDataChanged();
    }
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
        centerMuted.store(archive.muted);
        centerSolo.store(archive.solo);
        centerSource.store(archive.centerSource);
        centerGain.store(archive.centerGain);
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
} // namespace nst::ara

const ARA::ARAFactory* JUCE_CALLTYPE createARAFactory()
{
    return juce::ARADocumentControllerSpecialisation::createARAFactory<nst::ara::DocumentController>();
}

