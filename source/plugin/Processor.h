#pragma once

#include "ara/Document.h"
#include "ara/RenderTargets.h"
#include "plugin/ReaperKeyboard.h"

#include <JuceHeader.h>
#include <optional>
#include <vector>
#include "render/Job.h"
#include "render/Limits.h"

class Processor final : public juce::AudioProcessor,
                                private juce::Timer
                              , public juce::ChangeBroadcaster
                              , public juce::AudioProcessorARAExtension
{
public:
    Processor();
    explicit Processor(juce::File weightsPreferenceFile);
    ~Processor() override;

    const juce::String getName() const override { return "NST"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    ReaperKeyboard keyboardRouting;
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &keyboardRouting; }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    bool renderAraAudio(double strength, int steps, int seedLeft, int seedRight,
                     bool dualMode, int centerSource, const juce::String& prompt,
                     double cfg, double apg, const juce::String& negativePrompt);
    int getExportableResultCount() const;
    juce::Result exportResults(const juce::File& destination, bool directoryMode,
                               juce::StringArray& exportedFiles) const;
    void setCenterMuted(bool muted);
    void setCenterSolo(bool solo);
    void setCenterGainDb(double decibels);
    void setModeOptions(bool dualMode, int centerSource, int seedLeft, int seedRight);
    void setGenerationOptions(double strength, int steps, const juce::String& prompt);
    void setGuidanceOptions(double cfg, double apg, const juce::String& negativePrompt);
    void setControlHelpEnabled(bool enabled);
    bool getControlHelpEnabled() const { return controlHelpEnabled; }
    void setRenderFullSource(bool fullSource);
    void setChunkCount(int count);
    void setWeightsDirectory(const juce::String& path);
    void cancelRender();
    bool hasAraAudioRegions() const;
    bool isRendering() const { return rendering; }
    bool hasRenderError() const { return renderFailed; }
    int getSkippedSideItemCount() const { return skippedSideItemCount; }
    int getProgressPercent() const { return progressPercent; }
    struct RenderItemPosition { size_t current, total; };
    std::optional<RenderItemPosition> getActiveRenderItem() const;
    std::optional<double> getRenderElapsedSeconds() const;
    const juce::String& getStatus() const { return status; }
    double getSavedStrength() const { return savedStrength; }
    int getSavedSteps() const { return savedSteps; }
    bool getSavedRenderFullSource() const { return savedRenderFullSource; }
    int getSavedChunkCount() const { return savedChunkCount; }
    int getSavedSeedRight() const { return savedSeedRight; }
    int getSavedSeedLeft() const { return savedSeedLeft; }
    bool getSavedCenterMode() const { return savedCenterMode; }
    int getSavedCenterSource() const { return savedCenterSource; }
    bool getSavedCenterSolo() const { return savedCenterSolo; }
    bool getSavedCenterMuted() const { return savedCenterMuted; }
    double getSavedCenterGainDb() const { return savedCenterGainDb; }
    const juce::String& getSavedPrompt() const { return savedPrompt; }
    double getSavedCfg() const { return savedCfg; }
    double getSavedApg() const { return savedApg; }
    const juce::String& getSavedNegativePrompt() const { return savedNegativePrompt; }
    const juce::String& getWeightsDirectory() const { return savedWeightsDirectory; }
    juce::String getWeightsStatusLine() const;

private:
    void applyCenterOptions();
    void applyCenterOptions(nst::ara::DocumentController&, bool notifyHost) const;
    void notifySettingsChanged();
    juce::CriticalSection stateLock;
    bool restoringState = false;
    void timerCallback() override;
    bool finishRender(int exitCode, const juce::String& workerLog);
    void markRenderFailure(const juce::String& workerLog);
    bool pendingDocumentIsCurrent() const;
    void clearRenderBatch(bool notifyHost);
    void cleanupPendingFiles();
    void stopRenderTimer();
    struct ExportItem
    {
        std::shared_ptr<const nst::ara::RenderedTake> take;
        nst::ara::DocumentController* controller = nullptr;
        juce::Range<juce::int64> range;
    };
    std::vector<ExportItem> collectExportItems() const;
    struct RenderSettings
    {
        double strength = 0.3, cfg = 1.0, apg = 1.0;
        int steps = 8, seedLeft = 0, seedRight = 0, centerSource = 2;
        bool dualMode = false;
        juce::String prompt, negativePrompt, weightsDirectory;
        int chunkCount = 1;
    };
    std::vector<juce::ARAPlaybackRegion*> availableAraRegions() const;
    bool startNextRender();
    bool renderSource(juce::ARAAudioSource&, juce::Range<juce::int64>, const RenderSettings&);
    std::vector<nst::ara::RenderTarget> batchTargets;
    size_t batchIndex = 0;
    nst::ara::DocumentController* batchController = nullptr;
    RenderSettings batchSettings;

    std::unique_ptr<nst::native::RenderJob> renderJob;
    bool cancelRequested = false;
    bool rendering = false;
    bool renderFailed = false;
    int progressPercent = 0;
    int skippedSideItemCount = 0;
    std::optional<double> renderStartedMilliseconds;
    std::optional<double> lastRenderSeconds;
    juce::String renderTimingDetails;
    juce::String status;
    juce::File pendingWorkDirectory;
    juce::File pendingOutput;
    juce::File pendingLog;
    bool pendingDualMode = false;
    std::weak_ptr<const std::atomic<uint64_t>> pendingDocumentState;
    uint64_t pendingDocumentRevision = 0;
    double pendingRate = 44100.0;
    double savedStrength = 0.3;
    int savedSteps = 8;
    int savedChunkCount = 1;
    bool savedRenderFullSource = true;
    bool controlHelpEnabled = false;
    int savedSeedRight = 0;
    int savedSeedLeft = 0;
    bool savedCenterMode = nst::defaultCenterMode;
    int savedCenterSource = 2;
    bool savedCenterMuted = false;
    bool savedCenterSolo = false;
    double savedCenterGainDb = nst::defaultCenterGainDb;
    double savedCfg = 1.0;
    double savedApg = 1.0;
    juce::String savedPrompt;
    juce::String savedNegativePrompt;
    const juce::File weightsPreferenceFile;
    juce::String savedWeightsDirectory;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Processor)
};
