#pragma once

#include "ui/Buttons.h"
#include "ui/Choice.h"
#include "ui/ChunkSplit.h"
#include "ui/Progress.h"
#include "ui/ResultDrag.h"
#include "ui/Status.h"
#include "ui/TextControl.h"
#include "ui/Help.h"

#include "plugin/Processor.h"
#include "ui/NumberControl.h"
#include "ui/Style.h"
#include "ui/About.h"
#include "ui/WindowDragHandle.h"

#include <JuceHeader.h>
#include <array>

class Editor final : public juce::AudioProcessorEditor,
                                      private juce::AudioProcessorEditorARAExtension,
                                      private juce::Timer,
                                      private juce::FocusChangeListener,
                                      private juce::ChangeListener
{
public:
    explicit Editor(Processor&);
    ~Editor() override;
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void restoreProcessorState();
    std::array<nst::ui::ParameterControl*, 7> numericControls();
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
    void showAboutPage();
    void closeAboutPage();
    Processor& nstProcessor;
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
    nst::ui::ChoiceControl centerSource { "CENTER\nSOURCE", { "L", "R", "M", "S" } };
    nst::ui::RenderProgress renderProgress;
    nst::ui::ResultDragField dragResult;
    nst::ui::RailButton saveResult { "Save" };
    WindowDragHandle windowMoveArea { *this };
    nst::ui::ChunkSplit chunkSplit;
    nst::ui::RailButton aboutButton { "ABOUT" };
    nst::ui::ActionTile start { "Start", "STOP" };
    nst::ui::ActionTile loadWeights { "Load\nweights", "DOWNLOAD" };
    std::unique_ptr<juce::Component> aboutPage;
    std::unique_ptr<juce::FileChooser> weightsChooser;
    std::unique_ptr<juce::FileChooser> resultChooser;
    int weightsStatusTick = 0;
    juce::String weightsStatusText;
    void showExportError(const juce::String&);
    juce::String exportError;
    nst::ui::ControlHelp controlHelp { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Editor)
};
