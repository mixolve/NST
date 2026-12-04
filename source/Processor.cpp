#include "QueuedRegion.h"
#include "ModelFiles.h"
#include "Processor.h"
#include "Editor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <memory>

namespace
{
double stateNumber(const juce::XmlElement& xml, const char* name, double fallback)
{
    if (!xml.hasAttribute(name)) return fallback;
    const auto text = xml.getStringAttribute(name).trim();
    const auto* first = text.toRawUTF8();
    char* end = nullptr;
    const auto value = std::strtod(first, &end);
    return end != first && *end == 0 && std::isfinite(value) ? value : fallback;
}

juce::String readWeightsPreference(const juce::File& file)
{
    const auto path = file.loadFileAsString().trim();
    return path.isNotEmpty() && juce::File::isAbsolutePath(path) ? path : juce::String();
}

bool writeWeightsPreference(const juce::File& file, const juce::String& path)
{
    if (file.getParentDirectory().createDirectory().failed())
        return false;

    juce::TemporaryFile pending(file, juce::TemporaryFile::useHiddenFile);
    return pending.getFile().appendText(path) && pending.overwriteTargetFileWithTemporary();
}
}

Processor::Processor()
    : Processor(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                    .getChildFile("mixolve/NST/weights-directory.txt"))
{
}

Processor::Processor(juce::File preferenceFile)
    : AudioProcessor(BusesProperties()
          .withInput("Input", juce::AudioChannelSet::stereo(), true)
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      weightsPreferenceFile(std::move(preferenceFile)),
      savedWeightsDirectory(readWeightsPreference(weightsPreferenceFile))
{
    auto& random = juce::Random::getSystemRandom();
    savedSeedRight = random.nextInt(nst::maxSeed + 1);
    savedSeedLeft = random.nextInt(nst::maxSeed + 1);
    if (savedSeedLeft == savedSeedRight)
        savedSeedLeft = (savedSeedLeft + 1) % (nst::maxSeed + 1);
    startTimer(250);
}

Processor::~Processor()
{
    stopTimer();
    cancelRender();
    renderJob.reset();
    cleanupPendingFiles();
}

bool Processor::isBusesLayoutSupported(const BusesLayout& layout) const
{
    const auto input = layout.getMainInputChannelSet();
    const auto output = layout.getMainOutputChannelSet();
    return (input == juce::AudioChannelSet::mono() || input == juce::AudioChannelSet::stereo())
        && (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo());
}

void Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    prepareToPlayForARA(sampleRate, samplesPerBlock, getTotalNumOutputChannels(),
                        getProcessingPrecision());
}

void Processor::releaseResources()
{
    releaseResourcesForARA();
}

void Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    if (! isBoundToARA())
        return;
    const auto position = getPlayHead() != nullptr
        ? getPlayHead()->getPosition().orFallback(juce::AudioPlayHead::PositionInfo{})
        : juce::AudioPlayHead::PositionInfo{};
    // JUCE's helper invokes both renderers. Use a single signal path so the
    // editor renderer cannot apply M/S to already processed playback audio.
    if (auto* playback = getPlaybackRenderer<nst::ara::PlaybackRenderer>();
        playback != nullptr && playback->hasPlaybackRegions())
        playback->processBlock(buffer, isRealtime(), position);
    else if (auto* editor = getEditorRenderer<nst::ara::EditorRenderer>())
        editor->processBlock(buffer, isRealtime(), position);
}

juce::AudioProcessorEditor* Processor::createEditor()
{
    return new Editor(*this);
}

void Processor::getStateInformation(juce::MemoryBlock& result)
{
    const juce::ScopedLock lock(stateLock);
    juce::XmlElement xml("NST");
    xml.setAttribute("strength", savedStrength);
    xml.setAttribute("steps", savedSteps);
    xml.setAttribute("seedRight", savedSeedRight);
    xml.setAttribute("seedLeft", savedSeedLeft);
    xml.setAttribute("dualMode", savedDualMode);
    xml.setAttribute("monoSource", savedMonoSource);
    xml.setAttribute("muteCenter", savedCenterMuted);
    xml.setAttribute("soloCenter", savedCenterSolo);
    xml.setAttribute("centerGainDb", savedCenterGainDb);
    xml.setAttribute("prompt", savedPrompt);
    xml.setAttribute("cfg", savedCfg);
    xml.setAttribute("apg", savedApg);
    xml.setAttribute("negativePrompt", savedNegativePrompt);
    xml.setAttribute("weightsDirectory", savedWeightsDirectory);
    copyXmlToBinary(xml, result);
}

void Processor::setStateInformation(const void* data, int bytes)
{
    if (auto xml = getXmlFromBinary(data, bytes); xml != nullptr && xml->hasTagName("NST"))
    {
        const juce::MessageManagerLock uiLock;
        if (! uiLock.lockWasGained()) return;
        const juce::ScopedLock lock(stateLock);
        const juce::ScopedValueSetter<bool> restoring(restoringState, true);
        cancelRender();
        const auto strength = stateNumber(*xml, "strength", 0.3);
        savedStrength = std::isfinite(strength) ? juce::jlimit(nst::minStrength, nst::maxStrength, strength) : 0.3;
        savedSteps = juce::jlimit(1, nst::maxSteps, xml->getIntAttribute("steps", 8));
        savedSeedRight = juce::jlimit(0, nst::maxSeed, xml->getIntAttribute("seedRight", savedSeedRight));
        savedSeedLeft = juce::jlimit(0, nst::maxSeed, xml->getIntAttribute("seedLeft", savedSeedLeft));
        savedDualMode = xml->getBoolAttribute("dualMode", nst::defaultDualMode);
        savedMonoSource = juce::jlimit(0, 3, xml->getIntAttribute("monoSource", 2));
        setCenterMuted(xml->getBoolAttribute("muteCenter", false));
        setCenterSolo(xml->getBoolAttribute("soloCenter", false));
        setCenterGainDb(stateNumber(*xml, "centerGainDb", nst::defaultCenterGainDb));
        savedPrompt = xml->getStringAttribute("prompt", savedPrompt);
        savedCfg = nst::finiteClamp(stateNumber(*xml, "cfg", 1.0), 0.0, 4.0, 1.0);
        savedApg = nst::finiteClamp(stateNumber(*xml, "apg", 1.0), 0.0, 1.0, 1.0);
        savedNegativePrompt = xml->getStringAttribute("negativePrompt");
        const auto projectWeights = xml->getStringAttribute("weightsDirectory").trim();
        savedWeightsDirectory = projectWeights.isNotEmpty() ? projectWeights
            : readWeightsPreference(weightsPreferenceFile);
        applyCenterOptions();
        sendSynchronousChangeMessage();
    }
}

std::vector<juce::ARAPlaybackRegion*> Processor::trackRegions() const
{
    if (auto* renderer = getPlaybackRenderer<nst::ara::PlaybackRenderer>())
        if (auto regions = renderer->regions(); ! regions.empty())
            return regions;
    if (auto* renderer = getEditorRenderer<nst::ara::EditorRenderer>())
        if (auto regions = renderer->regions(); ! regions.empty())
            return regions;

    // Clip editors can run in a separate ARA instance from the renderers.
    // Use its host selection only while that editor is open.
    auto* messageManager = juce::MessageManager::getInstanceWithoutCreating();
    if (auto* view = getEditorView();
        view != nullptr && messageManager != nullptr && messageManager->isThisTheMessageThread()
        && getActiveEditor() != nullptr)
    {
        auto regions = view->getViewSelection().getEffectivePlaybackRegions<juce::ARAPlaybackRegion>();
        if (regions.size() == 1)
            return regions;
    }
    return {};
}

bool Processor::hasAraAudioRegions() const
{
    return !trackRegions().empty();
}

std::optional<Processor::RenderItemPosition> Processor::getActiveRenderItem() const
{
    if (rendering && batchIndex < batchTargets.size())
        return RenderItemPosition { batchIndex + 1, batchTargets.size() };

    return std::nullopt;
}

bool Processor::renderTrack(double strength, int steps, int seedLeft,
                                    int seedRight, bool dualMode, int monoSource,
                                    const juce::String& prompt, double cfg, double apg,
                                    const juce::String& negativePrompt)
{
    seedLeft = juce::jlimit(0, nst::maxSeed, seedLeft);
    seedRight = juce::jlimit(0, nst::maxSeed, seedRight);
    if (rendering)
    {
        status = "A render is already running";
        return false;
    }
    renderFailed = false;
    skippedSideItemCount = 0;
    const auto requestedAt = juce::Time::getMillisecondCounterHiRes();
    if (! isBoundToARA())
    {
        status = "No ARA connection. Open NST in ARA mode.";
        return false;
    }
    if (! std::isfinite(strength) || strength < nst::minStrength || strength > nst::maxStrength || steps < 1 || steps > nst::maxSteps)
    {
        status = "Check strength (0.1-0.8) and steps (1-16)";
        return false;
    }
    if (! std::isfinite(cfg) || cfg < 0.0 || cfg > 4.0
        || ! std::isfinite(apg) || apg < 0.0 || apg > 1.0)
    {
        status = "Check CFG (0-4) and APG (0-1)";
        return false;
    }
    if (dualMode && (monoSource < 0 || monoSource > 3))
    {
        status = "Choose L, R, M or S for the center source";
        return false;
    }
    const auto weightsPath = savedWeightsDirectory.trim();
    if (weightsPath.isEmpty() || ! juce::File::isAbsolutePath(weightsPath))
    {
        status = "Choose an absolute weights folder";
        return false;
    }
    const juce::File weightsDirectory(weightsPath);
    if (! weightsDirectory.isDirectory())
    {
        status = "Weights folder does not exist";
        return false;
    }
    for (const auto* name : nst::modelFiles)
        if (! weightsDirectory.getChildFile(name).existsAsFile())
        {
            status = "Missing weight: " + juce::String(name);
            return false;
        }
    auto regions = trackRegions();
    if (regions.empty())
    {
        status = "No ARA audio regions";
        return false;
    }
    auto* controller = nst::ara::controllerFor(regions.front());
    if (controller == nullptr)
    {
        status = "ARA document is unavailable";
        return false;
    }
    std::vector<RenderTarget> targets;
    for (auto* region : regions)
    {
        if (region == nullptr || nst::ara::controllerFor(region) != controller)
            continue;
        auto* modification = region->getAudioModification();
        auto* source = modification != nullptr ? modification->getAudioSource() : nullptr;
        if (source == nullptr || ! source->isSampleAccessEnabled())
        {
            status = "ARA did not grant access to track audio";
            return false;
        }
        const auto start = juce::jmax<juce::int64>(0,
            region->getStartInAudioModificationSamples());
        const auto end = juce::jmin<juce::int64>(source->getSampleCount(),
            region->getEndInAudioModificationSamples());
        if (end <= start || source->getSampleRate() <= 0.0)
            continue;
        const auto modificationId = juce::String::fromUTF8(
            modification->getPersistentID().c_str());
        auto found = std::find_if(targets.begin(), targets.end(), [&] (const auto& target)
            { return target.modificationId == modificationId; });
        if (found == targets.end())
            targets.push_back({ juce::String::fromUTF8(source->getPersistentID().c_str()),
                                modificationId, start, end, region->getStartInPlaybackTime() });
        else
        {
            found->start = juce::jmin(found->start, start);
            found->end = juce::jmax(found->end, end);
            found->playbackStart = juce::jmin(found->playbackStart,
                                              region->getStartInPlaybackTime());
        }
    }
    if (targets.empty())
    {
        status = "No readable audio on this track";
        return false;
    }
    if (dualMode && monoSource == 3)
    {
        juce::AudioBuffer<float> block(2, 4096);
        for (auto it = targets.begin(); it != targets.end();)
        {
            auto match = std::find_if(regions.begin(), regions.end(), [&] (auto* region)
            {
                auto* modification = region != nullptr ? region->getAudioModification() : nullptr;
                return modification != nullptr && juce::String::fromUTF8(
                    modification->getPersistentID().c_str()) == it->modificationId;
            });
            auto* source = match != regions.end() ? (*match)->getAudioModification()->getAudioSource() : nullptr;
            bool hasSide = false;
            if (source != nullptr && source->getChannelCount() >= 2)
            {
                juce::ARAAudioSourceReader sideReader(source);
                double sideEnergy = 0.0, sourceEnergy = 0.0;
                for (auto pos = it->start; pos < it->end; pos += block.getNumSamples())
                {
                    const auto count = static_cast<int>(juce::jmin<juce::int64>(
                        block.getNumSamples(), it->end - pos));
                    if (! sideReader.read(&block, 0, count, pos, true, true))
                    {
                        status = "Could not read audio for Side analysis";
                        return false;
                    }
                    const auto* left = block.getReadPointer(0);
                    const auto* right = block.getReadPointer(1);
                    for (int i = 0; i < count; ++i)
                    {
                        const auto l = static_cast<double>(left[i]);
                        const auto r = static_cast<double>(right[i]);
                        const auto side = 0.5 * (l - r);
                        sideEnergy += side * side;
                        sourceEnergy += 0.5 * (l * l + r * r);
                    }
                }
                // Ignore numerical noise: Side RMS must exceed -90 dBFS and
                // -60 dB relative to the stereo source RMS. Scan the entire item.
                hasSide = sideEnergy > static_cast<double>(it->end - it->start) * 1.0e-9
                    && sideEnergy > sourceEnergy * 1.0e-6;
            }
            if (! hasSide)
            {
                ++skippedSideItemCount;
                it = targets.erase(it);
            }
            else
                ++it;
        }
        if (targets.empty())
        {
            progressPercent = 0;
            completedRenderSeconds = -1.0;
            status = "NO SIDE TO PROCESS";
            return false;
        }
    }
    std::sort(targets.begin(), targets.end(), [] (const auto& a, const auto& b)
        { return a.playbackStart < b.playbackStart; });
    batchTargets = std::move(targets);
    batchIndex = 0;
    batchController = controller;
    batchSettings = { strength, cfg, apg, steps, seedLeft, seedRight,
                      monoSource, dualMode, prompt, negativePrompt,
                      weightsDirectory.getFullPathName() };
    setGenerationOptions(strength, steps, prompt);
    setModeOptions(dualMode, dualMode ? monoSource : savedMonoSource, seedLeft, seedRight);
    setGuidanceOptions(cfg, apg, negativePrompt);
    progressPercent = 0;
    renderStartedMilliseconds = requestedAt;
    completedRenderSeconds = -1.0;
    renderTimingDetails.clear();
    return startNextRender();
}

bool Processor::startNextRender()
{
    if (batchIndex >= batchTargets.size())
        return false;
    const auto& target = batchTargets[batchIndex];
    auto* region = batchController != nullptr
        ? nst::ara::findQueuedRegion<juce::ARAPlaybackRegion>(
            batchController->getDocument()->getAudioSources(),
            target.sourceId.toStdString(), target.modificationId.toStdString())
        : nullptr;
    if (region != nullptr && renderRegion(region, target.start, target.end, batchSettings))
        return true;
    if (region == nullptr)
        status = "Queued audio item is no longer present in the ARA document";
    markRenderFailure();
    if (batchIndex > 0 && batchController != nullptr)
        batchController->notifyRenderResultsChanged();
    batchTargets.clear();
    batchController = nullptr;
    return false;
}

bool Processor::renderRegion(juce::ARAPlaybackRegion* region,
                                     juce::int64 requestedStart, juce::int64 requestedEnd,
                                     const RenderSettings& settings)
{
    auto* source = region->getAudioModification()->getAudioSource();
    if (source == nullptr || ! source->isSampleAccessEnabled())
    {
        status = "ARA did not grant access to this item's audio";
        return false;
    }
    const auto sourceStart = juce::jmax<juce::int64>(0, requestedStart);
    const auto sourceEnd = juce::jmin<juce::int64>(source->getSampleCount(), requestedEnd);
    if (sourceEnd <= sourceStart || source->getSampleRate() <= 0.0)
    {
        status = "The ARA region is empty or invalid";
        return false;
    }
    auto* controller = nst::ara::controllerFor(region);
    const auto strength = settings.strength;
    const auto steps = settings.steps;
    const auto seedLeft = settings.seedLeft;
    const auto seedRight = settings.seedRight;
    const auto dualMode = settings.dualMode;
    const auto monoSource = settings.monoSource;
    const auto& prompt = settings.prompt;
    const auto cfg = settings.cfg;
    const auto apg = settings.apg;
    const auto& negativePrompt = settings.negativePrompt;

    pendingWorkDirectory = juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("NST_" + juce::Uuid().toString());
    if (! pendingWorkDirectory.createDirectory())
    {
        status = "Could not create temporary render files";
        return false;
    }
    pendingInput = pendingWorkDirectory.getChildFile("source.wav");
    pendingLog = pendingWorkDirectory.getChildFile("render.log");
    pendingOutput = pendingWorkDirectory.getChildFile("takes.wav");
    progressPercent = static_cast<int>(batchIndex * 100 / batchTargets.size());

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream(pendingInput.createOutputStream());
    if (stream == nullptr)
    {
        status = "Could not open the input WAV";
        cleanupPendingFiles();
        return false;
    }
    const auto options = juce::AudioFormatWriterOptions{}
        .withSampleRate(source->getSampleRate())
        .withChannelLayout(juce::AudioChannelSet::mono())
        .withBitsPerSample(24);
    auto writer = wav.createWriterFor(stream, options);
    if (writer == nullptr)
    {
        status = "Could not create the model input WAV";
        stream.reset();
        cleanupPendingFiles();
        return false;
    }

    juce::ARAAudioSourceReader reader(source);
    juce::AudioBuffer<float> sourceBlock(2, 4096), monoBlock(1, 4096);
    for (auto pos = sourceStart; pos < sourceEnd; pos += 4096)
    {
        const auto count = static_cast<int>(juce::jmin<juce::int64>(4096, sourceEnd - pos));
        if (! reader.read(&sourceBlock, 0, count, pos, true, true))
        {
            status = "ARA could not read the audio";
            writer.reset();
            cleanupPendingFiles();
            return false;
        }
        const auto* left = sourceBlock.getReadPointer(0);
        const auto* right = source->getChannelCount() > 1
            ? sourceBlock.getReadPointer(1) : left;
        auto* mono = monoBlock.getWritePointer(0);
        for (int i = 0; i < count; ++i)
        {
            mono[i] = dualMode ? nst::ara::centerSample(left[i], right[i], monoSource) : left[i];
        }
        if (! writer->writeFromAudioSampleBuffer(monoBlock, 0, count))
        {
            status = "Could not write the input WAV";
            writer.reset();
            cleanupPendingFiles();
            return false;
        }
    }
    writer.reset();

    nst::native::RenderRequest request;
    request.input = pendingInput;
    request.output = pendingOutput;
    request.log = pendingLog;
    request.weights = juce::File(settings.weightsDirectory);
    request.strength = static_cast<float>(strength);
    request.steps = steps;
    request.seedLeft = seedLeft;
    request.seedRight = seedRight;
    request.dual = dualMode;
    request.prompt = prompt;
    request.cfg = static_cast<float>(cfg);
    request.apg = static_cast<float>(apg);
    request.negativePrompt = negativePrompt.trim();
    cancelRequested = false;
    try { renderJob = std::make_unique<nst::native::RenderJob>(std::move(request)); }
    catch (const std::exception& error)
    {
        status = "Could not start SA3: " + juce::String::fromUTF8(error.what());
        cleanupPendingFiles();
        return false;
    }
    pendingController = controller;
    const auto documentState = controller->getStateToken();
    pendingDocumentState = documentState;
    pendingDocumentRevision = documentState->load(std::memory_order_acquire);
    pendingSourceId = juce::String::fromUTF8(source->getPersistentID().c_str());
    pendingModificationId = juce::String::fromUTF8(
        region->getAudioModification()->getPersistentID().c_str());
    pendingStart = sourceStart;
    pendingEnd = sourceEnd;
    pendingRate = source->getSampleRate();
    pendingDualMode = dualMode;
    rendering = true;
    status.clear();
    return true;
}

void Processor::notifySettingsChanged()
{
    if (!restoringState)
        updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
}

void Processor::applyCenterOptions()
{
    if (auto regions = trackRegions(); !regions.empty())
        if (auto* controller = nst::ara::controllerFor(regions.front()))
        {
            controller->setCenterMuted(savedCenterMuted, !restoringState);
            controller->setCenterSolo(savedCenterSolo && savedDualMode, !restoringState);
            controller->setCenterSource(savedMonoSource, !restoringState);
            controller->setCenterGain(juce::Decibels::decibelsToGain(static_cast<float>(savedCenterGainDb)), !restoringState);
        }
}

void Processor::setCenterMuted(bool muted)
{
    const juce::ScopedLock lock(stateLock);
    if (savedCenterMuted == muted && (!muted || !savedCenterSolo)) return;
    savedCenterMuted = muted;
    if (muted) savedCenterSolo = false;
    applyCenterOptions();
    notifySettingsChanged();
}

void Processor::setCenterSolo(bool solo)
{
    const juce::ScopedLock lock(stateLock);
    if (savedCenterSolo == solo && (!solo || !savedCenterMuted)) return;
    savedCenterSolo = solo;
    if (solo) savedCenterMuted = false;
    applyCenterOptions();
    notifySettingsChanged();
}

void Processor::setCenterGainDb(double decibels)
{
    const juce::ScopedLock lock(stateLock);
    const auto gain = nst::finiteClamp(decibels, nst::minCenterGainDb, nst::maxCenterGainDb,
                                       nst::defaultCenterGainDb);
    if (juce::approximatelyEqual(savedCenterGainDb, gain)) return;
    savedCenterGainDb = gain;
    applyCenterOptions();
    notifySettingsChanged();
}

void Processor::setModeOptions(bool dualMode, int monoSource, int seedLeft, int seedRight)
{
    const juce::ScopedLock lock(stateLock);
    monoSource = juce::jlimit(0, 3, monoSource);
    seedLeft = juce::jlimit(0, nst::maxSeed, seedLeft);
    seedRight = juce::jlimit(0, nst::maxSeed, seedRight);
    const auto changed = savedDualMode != dualMode || savedMonoSource != monoSource
        || savedSeedLeft != seedLeft || savedSeedRight != seedRight;
    savedDualMode = dualMode;
    savedMonoSource = monoSource;
    savedSeedLeft = seedLeft;
    savedSeedRight = seedRight;
    applyCenterOptions();
    if (changed) notifySettingsChanged();
}

void Processor::setGenerationOptions(double strength, int steps, const juce::String& prompt)
{
    const juce::ScopedLock lock(stateLock);
    strength = nst::finiteClamp(strength, nst::minStrength, nst::maxStrength, 0.3);
    steps = juce::jlimit(1, nst::maxSteps, steps);
    if (juce::approximatelyEqual(savedStrength, strength) && savedSteps == steps && savedPrompt == prompt) return;
    savedStrength = strength;
    savedSteps = steps;
    savedPrompt = prompt;
    notifySettingsChanged();
}

void Processor::setGuidanceOptions(double cfg, double apg, const juce::String& negativePrompt)
{
    const juce::ScopedLock lock(stateLock);
    cfg = nst::finiteClamp(cfg, 0.0, 4.0, 1.0);
    apg = nst::finiteClamp(apg, 0.0, 1.0, 1.0);
    if (juce::approximatelyEqual(savedCfg, cfg) && juce::approximatelyEqual(savedApg, apg) && savedNegativePrompt == negativePrompt) return;
    savedCfg = cfg;
    savedApg = apg;
    savedNegativePrompt = negativePrompt;
    notifySettingsChanged();
}

void Processor::setWeightsDirectory(const juce::String& path)
{
    const juce::ScopedLock lock(stateLock);
    const auto trimmed = path.trim();
    if (trimmed.isNotEmpty() && juce::File::isAbsolutePath(trimmed)
        && readWeightsPreference(weightsPreferenceFile) != trimmed
        && !writeWeightsPreference(weightsPreferenceFile, trimmed))
        juce::Logger::writeToLog("NST: Could not save the weights folder preference");

    if (savedWeightsDirectory == trimmed)
        return;
    savedWeightsDirectory = trimmed;
    notifySettingsChanged();
}

juce::String Processor::getWeightsStatusLine() const
{
    const auto path = savedWeightsDirectory.trim();
    if (path.isEmpty() || ! juce::File::isAbsolutePath(path))
        return "WAITING FOR LOADING WEIGHTS";

    const juce::File directory(path);
    if (! directory.isDirectory())
        return "WAITING FOR LOADING WEIGHTS";

    for (const auto* name : nst::modelFiles)
        if (! directory.getChildFile(name).existsAsFile())
            return "WAITING FOR LOADING WEIGHTS";

    return "LOADED | SA3 MEDIUM";
}

void Processor::cancelRender()
{
    if (renderJob)
    {
        cancelRequested = true;
        renderJob->cancel();
        status = "Stopping render...";
    }
    if (!restoringState && batchIndex > 0 && batchController != nullptr)
        batchController->notifyRenderResultsChanged();
    batchTargets.clear();
    batchController = nullptr;
    batchIndex = 0;
}

void Processor::timerCallback()
{
    if (! renderJob)
        return;
    const auto documentState = pendingDocumentState.lock();
    if (! documentState || documentState->load(std::memory_order_acquire) != pendingDocumentRevision)
    {
        // ARA undo/restore can run without loading processor state, or remove the document entirely.
        const juce::ScopedValueSetter<bool> restoring(restoringState, true);
        cancelRender();
    }
    const auto jobProgress = juce::jlimit(0, 99, renderJob->progress());
    const auto total = juce::jmax<size_t>(1, batchTargets.size());
    progressPercent = juce::jmax(progressPercent,
        static_cast<int>((batchIndex * 100 + static_cast<size_t>(jobProgress)) / total));
    if (! renderJob->isFinished())
        return;
    const auto exitCode = renderJob->exitCode();
    renderJob.reset();
    rendering = false;
    if (cancelRequested)
    {
        cancelRequested = false;
        cleanupPendingFiles();
        progressPercent = 0;
        status = "Render stopped";
        return;
    }
    if (! finishRender(exitCode))
    {
        markRenderFailure();
        if (batchIndex > 0 && batchController != nullptr)
            batchController->notifyRenderResultsChanged();
        batchTargets.clear();
        batchController = nullptr;
        return;
    }
    ++batchIndex;
    if (batchIndex < batchTargets.size())
    {
        startNextRender();
        return;
    }
    if (batchController != nullptr)
        batchController->notifyRenderResultsChanged();
    batchTargets.clear();
    batchController = nullptr;
    status.clear();
    completedRenderSeconds = (juce::Time::getMillisecondCounterHiRes()
        - renderStartedMilliseconds) / 1000.0;
    progressPercent = 100;
}

void Processor::markRenderFailure()
{
    renderFailed = true;
    rendering = false;
    status = "Item " + juce::String(static_cast<int>(batchIndex + 1)) + "/"
           + juce::String(static_cast<int>(batchTargets.size())) + ": " + status;
    auto logsRoot = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_WINDOWS
    const auto localAppData = juce::SystemStats::getEnvironmentVariable("LOCALAPPDATA", {});
    if (localAppData.isNotEmpty())
        logsRoot = juce::File(localAppData);
#endif
    const auto logs = logsRoot.getChildFile("mixolve/NST/logs");
    const auto log = logs.getChildFile("last-render-error.log");
    const auto diagnostic = status + "\nProgress: " + juce::String(progressPercent)
                          + "%\n" + renderTimingDetails + "\n";
    // Preserve a worker failure copied by finishRender, then append the batch error.
    if (logs.createDirectory().wasOk() && log.appendText(diagnostic))
        status += "\nLog: " + log.getFullPathName();
}

void Processor::cleanupPendingFiles()
{
    if (pendingWorkDirectory.isDirectory())
        pendingWorkDirectory.deleteRecursively();
    pendingWorkDirectory = juce::File();
    pendingInput = juce::File();
    pendingOutput = juce::File();
    pendingLog = juce::File();
    pendingController = nullptr;
    pendingSourceId.clear();
    pendingModificationId.clear();
}

bool Processor::finishRender(int exitCode)
{
    for (const auto& line : juce::StringArray::fromLines(pendingLog.loadFileAsString()))
        if (line.startsWith("NST_RENDER_TIMING "))
        {
            if (renderTimingDetails.isNotEmpty())
                renderTimingDetails += "\n\n";
            renderTimingDetails += "ITEM " + juce::String(static_cast<int>(batchIndex + 1))
                + "\n" + line.fromFirstOccurrenceOf("NST_RENDER_TIMING ", false, false)
                    .replace(" | ", "\n");
        }
    const auto result = pendingOutput;
    if (exitCode != 0 || ! result.existsAsFile())
    {
        const auto lines = juce::StringArray::fromLines(pendingLog.loadFileAsString().trim());
        const auto detail = lines.isEmpty() ? juce::String() : lines[lines.size() - 1].trim();
        status = exitCode == 0 ? "SA3 produced no audio"
                               : "SA3 failed (code " + juce::String(exitCode) + "): "
                                   + detail.substring(0, 100);
        // Keep the failure log outside the disposable audio work directory.
        auto logsRoot = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_WINDOWS
        const auto localAppData = juce::SystemStats::getEnvironmentVariable("LOCALAPPDATA", {});
        if (localAppData.isNotEmpty())
            logsRoot = juce::File(localAppData);
#endif
        const auto logs = logsRoot.getChildFile("mixolve/NST/logs");
        const auto savedLog = logs.getChildFile("last-render-error.log");
        if (logs.createDirectory().wasOk() && pendingLog.copyFileTo(savedLog))
            status += "\nLog: " + savedLog.getFullPathName();
        cleanupPendingFiles();
        return false;
    }
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader(
        wav.createReaderFor(result.createInputStream().release(), true));
    if (reader == nullptr || reader->numChannels < 2 || reader->lengthInSamples <= 1
        || reader->lengthInSamples > std::numeric_limits<int>::max())
    {
        status = "Could not open the rendered audio";
        reader.reset();
        cleanupPendingFiles();
        return false;
    }
    juce::AudioBuffer<float> audio(2, static_cast<int>(reader->lengthInSamples));
    if (! reader->read(&audio, 0, audio.getNumSamples(), 0, true, true))
    {
        status = "Could not read the rendered audio";
        reader.reset();
        cleanupPendingFiles();
        return false;
    }

    auto take = std::make_shared<nst::ara::RenderedTake>();
    take->sourceId = pendingSourceId;
    take->modificationId = pendingModificationId;
    take->sourceStart = pendingStart;
    take->sourceEnd = pendingEnd;
    take->sourceRate = pendingRate;
    take->renderedRate = reader->sampleRate;
    take->dualMode = pendingDualMode;
    if (pendingDualMode)
        take->left.assign(audio.getReadPointer(0),
                          audio.getReadPointer(0) + audio.getNumSamples());
    take->right.assign(audio.getReadPointer(1), audio.getReadPointer(1) + audio.getNumSamples());
    bool attached = false;
    if (pendingController != nullptr)
        for (auto* source : pendingController->getDocument()->getAudioSources())
            if (juce::String::fromUTF8(source->getPersistentID().c_str()) == pendingSourceId
                && source->getSampleCount() >= pendingEnd
                && std::abs(source->getSampleRate() - pendingRate) < 1.0e-6)
                for (auto* modification : source->getAudioModifications())
                    if (juce::String::fromUTF8(modification->getPersistentID().c_str())
                        == pendingModificationId)
                    {
                        take->source = source;
                        take->modification = modification;
                        pendingController->setCenterMuted(savedCenterMuted);
                        pendingController->setCenterSolo(savedCenterSolo && savedDualMode);
                        pendingController->setCenterSource(savedMonoSource);
                        pendingController->setCenterGain(juce::Decibels::decibelsToGain(
                            static_cast<float>(savedCenterGainDb)));
                        pendingController->publish(std::move(take), false);
                        attached = true;
                        break;
                    }
    if (!attached)
        status = "Source item changed during render; render it again";
    reader.reset();
    cleanupPendingFiles();
    return attached;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Processor();
}
