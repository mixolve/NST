#include "ara/Archive.h"
#include "render/ChunkPlan.h"
#include "ara/Renderers.h"
#include "render/RequiredWeights.h"
#include "plugin/Processor.h"
#include "ui/Editor.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <memory>
#include <utility>

namespace
{
juce::ARAAudioSource* findAudioSource(nst::ara::DocumentController& controller, const std::string& id)
{
    const auto& sources = controller.getDocument()->getAudioSources<juce::ARAAudioSource>();
    const auto found = std::find_if(sources.begin(), sources.end(), [&id](auto* source)
    {
        return source->getPersistentID() == id;
    });
    return found != sources.end() ? *found : nullptr;
}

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
    // JUCE invokes both renderers by default, which can apply M/S twice to playback audio.
    if (auto* playback = getPlaybackRenderer<nst::ara::PlaybackRenderer>();
        playback != nullptr && playback->renderAssignedRegions(buffer, isRealtime(), position))
        return;
    if (auto* editor = getEditorRenderer<nst::ara::EditorRenderer>())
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
    xml.setAttribute("chunkCount", savedChunkCount);
    xml.setAttribute("renderFullSource", savedRenderFullSource);
    xml.setAttribute("controlHelpEnabled", controlHelpEnabled);
    xml.setAttribute("seedRight", savedSeedRight);
    xml.setAttribute("seedLeft", savedSeedLeft);
    xml.setAttribute("dualMode", savedCenterMode);
    xml.setAttribute("monoSource", savedCenterSource);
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
        savedStrength = juce::jlimit(nst::minStrength, nst::maxStrength, strength);
        savedSteps = juce::jlimit(1, nst::maxSteps, xml->getIntAttribute("steps", 8));
        const auto chunkCount = xml->getIntAttribute("chunkCount", 1);
        savedChunkCount = nst::isChunkCount(chunkCount) ? chunkCount : 1;
        savedRenderFullSource = xml->getBoolAttribute("renderFullSource", true);
        controlHelpEnabled = xml->getBoolAttribute("controlHelpEnabled", false);
        savedSeedRight = juce::jlimit(0, nst::maxSeed, xml->getIntAttribute("seedRight", savedSeedRight));
        savedSeedLeft = juce::jlimit(0, nst::maxSeed, xml->getIntAttribute("seedLeft", savedSeedLeft));
        savedCenterMode = xml->getBoolAttribute("dualMode", nst::defaultCenterMode);
        savedCenterSource = juce::jlimit(0, 3, xml->getIntAttribute("monoSource", 2));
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

std::vector<juce::ARAPlaybackRegion*> Processor::availableAraRegions() const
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
    return !availableAraRegions().empty();
}

std::optional<Processor::RenderItemPosition> Processor::getActiveRenderItem() const
{
    if (rendering && batchIndex < batchTargets.size())
        return RenderItemPosition { batchIndex + 1, batchTargets.size() };

    return std::nullopt;
}

bool Processor::renderAraAudio(double strength, int steps, int seedLeft,
                                    int seedRight, bool dualMode, int centerSource,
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
    renderFailed = true;
    skippedSideItemCount = 0;
    lastRenderSeconds.reset();
    const auto requestedAt = juce::Time::getMillisecondCounterHiRes();
    if (! isBoundToARA())
    {
        status = "No ARA connection. Open NST in ARA mode.";
        return false;
    }
    if (! std::isfinite(strength) || strength < nst::minStrength || strength > nst::maxStrength || steps < 1 || steps > nst::maxSteps)
    {
        status = "Check strength (0-100) and steps (1-16)";
        return false;
    }
    if (! std::isfinite(cfg) || cfg < 0.0 || cfg > 4.0
        || ! std::isfinite(apg) || apg < 0.0 || apg > 1.0)
    {
        status = "Check CFG (0-4) and APG (0-1)";
        return false;
    }
    if (dualMode && (centerSource < 0 || centerSource > 3))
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
    auto regions = availableAraRegions();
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
    std::vector<nst::ara::RenderTarget> targets;
    for (auto* region : regions)
    {
        if (region == nullptr || nst::ara::controllerFor(region) != controller)
            continue;
        auto* modification = region->getAudioModification();
        auto* source = modification != nullptr ? modification->getAudioSource() : nullptr;
        if (source == nullptr || ! source->isSampleAccessEnabled())
        {
            status = "ARA did not grant access to the source audio";
            return false;
        }
        if (source->getSampleRate() <= 0.0)
            continue;

        nst::ara::addRenderTarget(targets, savedRenderFullSource, source->getPersistentID(),
            modification->getPersistentID(), source->getSampleCount(),
            region->getStartInAudioModificationSamples(), region->getEndInAudioModificationSamples(),
            region->getStartInPlaybackTime());
    }
    if (targets.empty())
    {
        status = "No readable ARA audio";
        return false;
    }
    if (dualMode && centerSource == 3)
    {
        juce::AudioBuffer<float> block(2, 4096);
        for (auto it = targets.begin(); it != targets.end();)
        {
            auto* source = findAudioSource(*controller, it->sourceId);
            bool hasSide = false;
            if (source != nullptr && source->getChannelCount() >= 2)
            {
                juce::ARAAudioSourceReader sideReader(source);
                double sideEnergy = 0.0, sourceEnergy = 0.0;
                const auto sourceEnd = it->range.getEnd();
                for (auto pos = it->range.getStart(); pos < sourceEnd; pos += block.getNumSamples())
                {
                    const auto count = static_cast<int>(juce::jmin<juce::int64>(
                        block.getNumSamples(), sourceEnd - pos));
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
                // The absolute floor and the source-relative floor both exclude numerical residue.
                hasSide = sideEnergy > static_cast<double>(it->range.getLength()) * 1.0e-9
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
            renderFailed = false;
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
                      centerSource, dualMode, prompt, negativePrompt,
                      weightsDirectory.getFullPathName(), savedChunkCount };
    setGenerationOptions(strength, steps, prompt);
    setModeOptions(dualMode, dualMode ? centerSource : savedCenterSource, seedLeft, seedRight);
    setGuidanceOptions(cfg, apg, negativePrompt);
    progressPercent = 0;
    renderStartedMilliseconds = requestedAt;
    renderTimingDetails.clear();
    return startNextRender();
}

bool Processor::startNextRender()
{
    if (batchIndex >= batchTargets.size())
        return false;
    const auto& target = batchTargets[batchIndex];
    auto* source = batchController != nullptr ? findAudioSource(*batchController, target.sourceId) : nullptr;
    if (source == nullptr || source->getSampleCount() != target.sourceLength)
        status = "Queued audio source changed or is no longer available";
    else if (renderSource(*source, target.range, batchSettings))
        return true;
    markRenderFailure({});
    clearRenderBatch(batchIndex > 0);
    return false;
}

bool Processor::renderSource(juce::ARAAudioSource& source, juce::Range<juce::int64> range,
                             const RenderSettings& settings)
{
    if (!source.isSampleAccessEnabled())
    {
        status = "ARA did not grant access to the source audio";
        return false;
    }
    const auto sourceEnd = range.getEnd();
    const auto sourceRate = source.getSampleRate();
    if (range.getLength() <= 1 || !std::isfinite(sourceRate) || sourceRate <= 0.0)
    {
        status = "The ARA source is empty or invalid";
        return false;
    }
    const auto renderedLength = static_cast<double>(range.getLength()) * nst::native::modelSampleRate / sourceRate;
    if (range.getLength() > std::numeric_limits<int>::max() || renderedLength > nst::ara::maxArchivedSamples)
    {
        status = "The audio range is too long to render and store";
        return false;
    }

    const auto strength = settings.strength;
    const auto steps = settings.steps;
    const auto seedLeft = settings.seedLeft;
    const auto seedRight = settings.seedRight;
    const auto dualMode = settings.dualMode;
    const auto centerSource = settings.centerSource;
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
    const auto input = pendingWorkDirectory.getChildFile("source.wav");
    pendingLog = pendingWorkDirectory.getChildFile("render.log");
    pendingOutput = pendingWorkDirectory.getChildFile("takes.wav");
    progressPercent = static_cast<int>(batchIndex * 100 / batchTargets.size());

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream(input.createOutputStream());
    if (stream == nullptr)
    {
        status = "Could not open the input WAV";
        return false;
    }
    const auto options = juce::AudioFormatWriterOptions{}
        .withSampleRate(sourceRate)
        .withChannelLayout(juce::AudioChannelSet::mono())
        .withBitsPerSample(24);
    auto writer = wav.createWriterFor(stream, options);
    if (writer == nullptr)
    {
        status = "Could not create the model input WAV";
        return false;
    }

    juce::ARAAudioSourceReader reader(&source);
    juce::AudioBuffer<float> sourceBlock(2, 4096), monoBlock(1, 4096);
    for (auto pos = range.getStart(); pos < sourceEnd; pos += 4096)
    {
        const auto count = static_cast<int>(juce::jmin<juce::int64>(4096, sourceEnd - pos));
        if (! reader.read(&sourceBlock, 0, count, pos, true, true))
        {
            status = "ARA could not read the audio";
            return false;
        }
        const auto* left = sourceBlock.getReadPointer(0);
        const auto* right = source.getChannelCount() > 1
            ? sourceBlock.getReadPointer(1) : left;
        auto* mono = monoBlock.getWritePointer(0);
        for (int i = 0; i < count; ++i)
        {
            mono[i] = dualMode ? nst::ara::centerSample(left[i], right[i], centerSource) : left[i];
        }
        if (! writer->writeFromAudioSampleBuffer(monoBlock, 0, count))
        {
            status = "Could not write the input WAV";
            return false;
        }
    }
    writer.reset();

    nst::native::RenderRequest request;
    request.input = input;
    request.output = pendingOutput;
    request.log = pendingLog;
    request.weights = juce::File(settings.weightsDirectory);
    request.strength = static_cast<float>(strength);
    request.steps = steps;
    request.chunkCount = settings.chunkCount;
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
        return false;
    }
    const auto documentState = batchController->getStateToken();
    pendingDocumentState = documentState;
    pendingDocumentRevision = documentState->load(std::memory_order_acquire);
    pendingRate = sourceRate;
    pendingDualMode = dualMode;
    rendering = true;
    renderFailed = false;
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
    if (auto regions = availableAraRegions(); !regions.empty())
        if (auto* controller = nst::ara::controllerFor(regions.front()))
            applyCenterOptions(*controller, !restoringState);
}

void Processor::applyCenterOptions(nst::ara::DocumentController& controller, bool notifyHost) const
{
    controller.setCenterOptions(savedCenterMuted, savedCenterSolo && savedCenterMode, savedCenterSource,
        juce::Decibels::decibelsToGain(static_cast<float>(savedCenterGainDb)), notifyHost);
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

void Processor::setModeOptions(bool dualMode, int centerSource, int seedLeft, int seedRight)
{
    const juce::ScopedLock lock(stateLock);
    centerSource = juce::jlimit(0, 3, centerSource);
    seedLeft = juce::jlimit(0, nst::maxSeed, seedLeft);
    seedRight = juce::jlimit(0, nst::maxSeed, seedRight);
    const auto changed = savedCenterMode != dualMode || savedCenterSource != centerSource
        || savedSeedLeft != seedLeft || savedSeedRight != seedRight;
    savedCenterMode = dualMode;
    savedCenterSource = centerSource;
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

void Processor::setControlHelpEnabled(bool enabled)
{
    const juce::ScopedLock lock(stateLock);
    if (controlHelpEnabled == enabled)
        return;
    controlHelpEnabled = enabled;
    notifySettingsChanged();
}

void Processor::setRenderFullSource(bool fullSource)
{
    const juce::ScopedLock lock(stateLock);
    if (savedRenderFullSource == fullSource)
        return;

    savedRenderFullSource = fullSource;
    notifySettingsChanged();
}

void Processor::setChunkCount(int count)
{
    const juce::ScopedLock lock(stateLock);
    if (!nst::isChunkCount(count) || count == savedChunkCount)
        return;

    savedChunkCount = count;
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
    clearRenderBatch(!restoringState && batchIndex > 0 && pendingDocumentIsCurrent());
}

bool Processor::pendingDocumentIsCurrent() const
{
    const auto documentState = pendingDocumentState.lock();
    return documentState != nullptr
        && documentState->load(std::memory_order_acquire) == pendingDocumentRevision;
}

void Processor::clearRenderBatch(bool notifyHost)
{
    auto* controller = std::exchange(batchController, nullptr);
    batchTargets.clear();
    batchIndex = 0;
    if (notifyHost && controller != nullptr)
        controller->notifyRenderResultsChanged();
}

std::optional<double> Processor::getRenderElapsedSeconds() const
{
    if (!renderStartedMilliseconds)
        return lastRenderSeconds;

    return (juce::Time::getMillisecondCounterHiRes() - *renderStartedMilliseconds) / 1000.0;
}

void Processor::stopRenderTimer()
{
    lastRenderSeconds = getRenderElapsedSeconds();
    renderStartedMilliseconds.reset();
}

void Processor::timerCallback()
{
    if (! renderJob)
        return;
    if (!cancelRequested && !pendingDocumentIsCurrent())
    {
        // ARA undo/restore can run without loading processor state, or remove the document entirely.
        const juce::ScopedValueSetter<bool> restoring(restoringState, true);
        cancelRender();
    }
    if (!cancelRequested && batchIndex < batchTargets.size())
    {
        const auto jobProgress = static_cast<size_t>(juce::jlimit(0, 99, renderJob->progress()));
        progressPercent = juce::jmax(progressPercent,
            static_cast<int>((batchIndex * 100 + jobProgress) / batchTargets.size()));
    }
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
        stopRenderTimer();
        status = "Render stopped";
        return;
    }
    const auto workerLog = pendingLog.loadFileAsString();
    if (!finishRender(exitCode, workerLog))
    {
        markRenderFailure(workerLog);
        clearRenderBatch(batchIndex > 0);
        return;
    }
    cleanupPendingFiles();
    ++batchIndex;
    if (batchIndex < batchTargets.size())
    {
        startNextRender();
        return;
    }
    stopRenderTimer();
    status.clear();
    clearRenderBatch(true);
}

void Processor::markRenderFailure(const juce::String& workerLog)
{
    stopRenderTimer();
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
    if (logs.createDirectory().wasOk() && log.replaceWithText(diagnostic + workerLog))
        status += "\nLog: " + log.getFullPathName();
    cleanupPendingFiles();
}

void Processor::cleanupPendingFiles()
{
    if (pendingWorkDirectory.isDirectory())
        pendingWorkDirectory.deleteRecursively();
    pendingWorkDirectory = juce::File();
    pendingOutput = juce::File();
    pendingLog = juce::File();
    pendingDocumentState.reset();
}

bool Processor::finishRender(int exitCode, const juce::String& workerLog)
{
    for (const auto& line : juce::StringArray::fromLines(workerLog))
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
        const auto lines = juce::StringArray::fromLines(workerLog.trim());
        const auto detail = lines.isEmpty() ? juce::String() : lines[lines.size() - 1].trim();
        status = exitCode == 0 ? "SA3 produced no audio"
                               : "SA3 failed (code " + juce::String(exitCode) + "): "
                                   + detail.substring(0, 100);
        return false;
    }
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader(
        wav.createReaderFor(result.createInputStream().release(), true));
    if (reader == nullptr || reader->numChannels < 2 || reader->lengthInSamples <= 1
        || reader->lengthInSamples > std::numeric_limits<int>::max())
    {
        status = "Could not open the rendered audio";
        return false;
    }
    juce::AudioBuffer<float> audio(2, static_cast<int>(reader->lengthInSamples));
    if (! reader->read(&audio, 0, audio.getNumSamples(), 0, true, true))
    {
        status = "Could not read the rendered audio";
        return false;
    }

    const auto& target = batchTargets[batchIndex];
    auto* source = batchController != nullptr ? findAudioSource(*batchController, target.sourceId) : nullptr;
    if (source != nullptr && source->getSampleCount() == target.sourceLength
        && juce::approximatelyEqual(source->getSampleRate(), pendingRate))
    {
        auto generated = std::make_shared<nst::ara::GeneratedAudio>();
        if (pendingDualMode)
            generated->left.assign(audio.getReadPointer(0), audio.getReadPointer(0) + audio.getNumSamples());
        generated->right.assign(audio.getReadPointer(1), audio.getReadPointer(1) + audio.getNumSamples());

        std::vector<std::shared_ptr<const nst::ara::RenderedTake>> takes;
        for (auto* modification : source->getAudioModifications())
        {
            const auto& id = modification->getPersistentID();
            if (std::find(target.modificationIds.begin(), target.modificationIds.end(), id)
                == target.modificationIds.end())
                continue;

            auto take = std::make_shared<nst::ara::RenderedTake>();
            take->source = source;
            take->modification = modification;
            take->sourceId = juce::String::fromUTF8(target.sourceId.c_str());
            take->modificationId = juce::String::fromUTF8(id.c_str());
            take->sourceStart = target.range.getStart();
            take->sourceEnd = target.range.getEnd();
            take->sourceRate = pendingRate;
            take->renderedRate = reader->sampleRate;
            take->dualMode = pendingDualMode;
            take->audio = generated;
            takes.push_back(std::move(take));
        }
        if (!takes.empty())
        {
            applyCenterOptions(*batchController, false);
            batchController->publish(std::move(takes));
            return true;
        }
    }
    status = "Audio source or item changed during render; render it again";
    return false;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Processor();
}
