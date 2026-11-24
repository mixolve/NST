#pragma once

#include "Controls.h"

#include "Processor.h"
#include "ParameterControl.h"
#include "Theme.h"
#include "InfoPopup.h"
#include "WindowDragHandle.h"

#include <JuceHeader.h>

class Editor final : public juce::AudioProcessorEditor,
                                      private juce::AudioProcessorEditorARAExtension,
                                      private juce::Timer,
                                      private juce::FocusChangeListener,
                                      private juce::ChangeListener,
                                      private juce::KeyListener
{
public:
    explicit Editor(Processor&);
    ~Editor() override;
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    static bool isSvgExportGesture(const juce::KeyPress&);

private:
    bool keyPressed(const juce::KeyPress& key,juce::Component*) override { return keyPressed(key); }
    juce::Component::SafePointer<juce::Component> shortcutFocus;
#if JUCE_MAC
    void* svgShortcut=nullptr;
#endif
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void restoreProcessorState();
    void timerCallback() override;
    void globalFocusChanged(juce::Component*) override;
    void updateModeControls();
    void rememberModeOptions();
    void rememberGenerationOptions();
    void updateGuidanceControls();
    void rememberGuidanceOptions();
    void refreshWeightsStatus();
    void saveResults();
    void dragResults();
    void showInfoPopup();
    void closeInfoPopup();
    Processor& nstProcessor;
    nst::ui::LookAndFeel theme;
    nst::ui::BoxLabel modeLabel, sourceLabel,
                promptLabel, negativePromptLabel;
    nst::ui::PassiveStatusLine weightsStatus;
    juce::Slider strength, steps, centerGain, cfg, apg, seedLeft, seedRight;
    nst::ui::ParameterControl strengthControl { "Strength", strength, 0.3 };
    nst::ui::ParameterControl stepsControl { "Steps", steps, 8.0 };
    nst::ui::ParameterControl centerGainControl {
        "Center-gain", centerGain, -6.0,
        2 * (nst::ui::iconControlSize + nst::ui::gap) };
    nst::ui::ParameterControl cfgControl { "CFG", cfg, 1.0 };
    nst::ui::ParameterControl apgControl { "APG", apg, 1.0 };
    nst::ui::ParameterControl seedLeftControl { "Seed-L", seedLeft, 0.0 };
    nst::ui::ParameterControl seedRightControl { "Seed-R", seedRight, 0.0 };
    nst::ui::BoxTextEditor prompt, negativePrompt;
    nst::ui::BoxComboBox modeChoice;
    nst::ui::TablerIconToggleButton muteCenter { "volume-off" };
    nst::ui::TablerIconToggleButton soloCenter { "headphones" };
    nst::ui::BoxComboBox monoSource;
    double progressValue = 0.0;
    juce::ProgressBar progressBar { progressValue };
    nst::ui::ResultDragButton dragResult;
    juce::TextButton saveResult { "Save" };
    WindowDragHandle moveHandle { *this };
    nst::ui::TablerIconToggleButton infoButton { "at" };
    juce::TextButton render { "Process" }, stop { "Stop" }, randomize { "Randomize" },
                     browseWeights { "Load-weights" },
                     downloadWeights { "Download-weights" };
    std::unique_ptr<juce::Component> infoPopup;
    std::unique_ptr<juce::FileChooser> weightsChooser;
    std::unique_ptr<juce::FileChooser> resultChooser;
    int weightsStatusTick = 0;
    void showProgressError(const juce::String&);
    juce::String progressError;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Editor)
};
