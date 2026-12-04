#pragma once

#include "Controls.h"
#include "ControlHelp.h"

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
    void describeControls();
    void saveResults();
    void dragResults();
    void randomizeSeed(juce::Slider& seed, const juce::Slider& other);
    void showInfoPopup();
    void closeInfoPopup();
    Processor& nstProcessor;
    nst::ui::LookAndFeel theme;
    juce::Rectangle<int> aboutBounds() const;
    juce::Component mainRow, processRow, actionsRow, promptsRow;
    nst::ui::PassiveStatusLine statusLine;
    juce::Slider strength, steps, centerGain, cfg, apg, seedLeft, seedRight;
    nst::ui::ParameterControl strengthControl { "Strength", strength, 0.3 };
    nst::ui::ParameterControl stepsControl { "Steps", steps, 8.0 };
    nst::ui::ParameterControl centerGainControl { "Center-gain", centerGain, nst::defaultCenterGainDb };
    nst::ui::ParameterControl cfgControl { "CFG", cfg, 1.0 };
    nst::ui::ParameterControl apgControl { "APG", apg, 1.0 };
    nst::ui::ParameterControl seedLeftControl { "Seed-L", seedLeft, std::nullopt };
    nst::ui::ParameterControl seedRightControl { "Seed-R", seedRight, std::nullopt };
    nst::ui::TextParameter prompt { "PROMPT" }, negativePrompt { "PROMPT\nNEGATIVE" };
    nst::ui::ChoiceControl modeChoice { "MODE", { "SOURCE L + R", "CENTER + L/R" } };
    nst::ui::InlineActionButton muteCenter { "MUTE" };
    nst::ui::RailButton soloCenter { "CENTER\nSOLO", nst::ui::RailButton::Mode::toggle };
    nst::ui::ChoiceControl monoSource { "CENTER\nSOURCE", { "L", "R", "M", "S" } };
    double progressValue = 0.0;
    juce::ProgressBar progressBar { progressValue };
    nst::ui::ResultDragField dragResult;
    nst::ui::RailButton saveResult { "Save" };
    WindowDragHandle windowMoveArea { *this };
    nst::ui::RailButton aboutButton { "ABOUT" };
    nst::ui::ActionTile start { "Start", "STOP" };
    nst::ui::ActionTile loadWeights { "Load\nweights", "DOWNLOAD" };
    std::unique_ptr<juce::Component> infoPopup;
    std::unique_ptr<juce::FileChooser> weightsChooser;
    std::unique_ptr<juce::FileChooser> resultChooser;
    int weightsStatusTick = 0;
    juce::String weightsStatusText;
    void showProgressError(const juce::String&);
    juce::String progressError;
    nst::ui::ControlHelp controlHelp { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Editor)
};
