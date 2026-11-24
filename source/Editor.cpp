#include "Editor.h"
#include "SvgExport.h"
#include "ModelFiles.h"

#include <array>
#include <cmath>

namespace
{
juce::String seedText(int value)
{
    return juce::String::formatted("%05d", juce::jlimit(0, nst::maxSeed, value));
}
}

Editor::Editor(Processor& p)
    : juce::AudioProcessorEditor(&p),
      juce::AudioProcessorEditorARAExtension(&p), nstProcessor(p)
{
    getProperties().set("emptyEditorBackground",true);
    setLookAndFeel(&theme);
    setMouseClickGrabsKeyboardFocus(false);
    modeLabel.setText("Mode", juce::dontSendNotification);
    sourceLabel.setText("Center-source", juce::dontSendNotification);
    promptLabel.setText("Prompt", juce::dontSendNotification);
    negativePromptLabel.setText("Prompt-negative", juce::dontSendNotification);

    modeLabel.setName("mode-label");
    modeChoice.setName("mode-value");
    sourceLabel.setName("center-source-label");
    monoSource.setName("center-source-value");
    promptLabel.setName("prompt-label");
    prompt.setName("prompt-value");
    negativePromptLabel.setName("prompt-negative-label");
    negativePrompt.setName("prompt-negative-value");
    weightsStatus.setName("weights-status");
    progressBar.setName("progress");

    strength.setRange(nst::minStrength, nst::maxStrength, 0.0001);
    strength.textFromValueFunction = [] (double value)
    {
        const auto percent = 100.0 * (value - nst::minStrength)
            / (nst::maxStrength - nst::minStrength);
        return juce::String(juce::roundToInt(juce::jlimit(0.0, 100.0, percent)));
    };
    strength.valueFromTextFunction = [] (const juce::String& text)
    {
        const auto percent = juce::jlimit(0.0, 100.0,
            text.replaceCharacter(',', '.').getDoubleValue());
        return nst::minStrength + percent / 100.0
            * (nst::maxStrength - nst::minStrength);
    };
    strength.setValue(nstProcessor.getSavedStrength());
    strength.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    centerGain.setRange(-24.0, 6.0, 0.5);
    centerGain.textFromValueFunction = [] (double value)
    {
        return juce::String::formatted("%+06.2f", value);
    };
    centerGain.setValue(nstProcessor.getSavedCenterGainDb(), juce::dontSendNotification);
    centerGain.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    steps.setRange(1, 16, 1);
    steps.setValue(nstProcessor.getSavedSteps());
    steps.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    cfg.setRange(0.0, 4.0, 0.05);
    cfg.setValue(nstProcessor.getSavedCfg(), juce::dontSendNotification);
    cfg.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    apg.setRange(0.0, 1.0, 0.05);
    apg.setValue(nstProcessor.getSavedApg(), juce::dontSendNotification);
    apg.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    for (auto* seed : { &seedLeft, &seedRight })
    {
        seed->setRange(0, nst::maxSeed, 1);
        seed->setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        seed->textFromValueFunction = [] (double value) { return seedText(juce::roundToInt(value)); };
    }
    seedLeft.setValue(nstProcessor.getSavedSeedLeft(), juce::dontSendNotification);
    seedRight.setValue(nstProcessor.getSavedSeedRight(), juce::dontSendNotification);
    modeChoice.addItem("SOURCE L + R", 1);
    modeChoice.addItem("CENTER + L/R", 2);
    modeChoice.setSelectedId(nstProcessor.getSavedDualMode() ? 2 : 1,
                             juce::dontSendNotification);
    monoSource.addItemList({ "L", "R", "M", "S" }, 1);
    monoSource.setJustificationType(juce::Justification::centred);
    monoSource.setSelectedId(nstProcessor.getSavedMonoSource() + 1, juce::dontSendNotification);
    muteCenter.setToggleState(nstProcessor.getSavedCenterMuted(), juce::dontSendNotification);
    soloCenter.setToggleState(nstProcessor.getSavedCenterSolo(), juce::dontSendNotification);
    soloCenter.setName("CENTER-SOLO");
    muteCenter.setName("CENTER MUTE");
    prompt.setText(nstProcessor.getSavedPrompt());
    negativePrompt.setText(nstProcessor.getSavedNegativePrompt(), false);
    refreshWeightsStatus();

    for (auto* label : std::array<juce::Label*, 4> { &modeLabel, &sourceLabel,
                                                    &promptLabel, &negativePromptLabel })
    {
        label->setFont(nst::ui::font());
        label->setJustificationType(juce::Justification::centredLeft);
        label->setColour(juce::Label::textColourId, nst::ui::white);
        label->setColour(juce::Label::backgroundColourId, nst::ui::dark);
        label->setColour(juce::Label::outlineColourId, nst::ui::light);
    }

    for (auto* editor : std::array<nst::ui::BoxTextEditor*, 2> {
             &prompt, &negativePrompt })
    {
        editor->setJustification(juce::Justification::centred);
        editor->applyFontToAllText(nst::ui::font());
        editor->setHorizontalTextInset(nst::ui::gap);
    }

    for (auto* component : std::array<juce::Component*, 28> {
             &modeLabel, &sourceLabel,
             &promptLabel, &negativePromptLabel,
             &weightsStatus,
             &strengthControl, &stepsControl, &centerGainControl,
             &cfgControl, &apgControl, &seedLeftControl, &seedRightControl,
             &prompt, &negativePrompt,
             &modeChoice, &muteCenter, &soloCenter, &monoSource, &progressBar,
             &dragResult, &saveResult,
             &render, &stop, &randomize, &browseWeights, &downloadWeights,
             &moveHandle, &infoButton })
        addAndMakeVisible(component);

    infoButton.setClickingTogglesState(false);
    infoButton.onClick = [this] { showInfoPopup(); };
    dragResult.onBeginDrag = [this] { dragResults(); };
    saveResult.onClick = [this] { saveResults(); };

    browseWeights.onClick = [this]
    {
        auto initial = juce::File(nstProcessor.getWeightsDirectory());
        if (! initial.isDirectory())
            initial = juce::File::getSpecialLocation(juce::File::userHomeDirectory);
        weightsChooser = std::make_unique<juce::FileChooser>("Select SA3 weights folder", initial);
        weightsChooser->launchAsync(juce::FileBrowserComponent::openMode
                                    | juce::FileBrowserComponent::canSelectDirectories,
            [this] (const juce::FileChooser& chooser)
            {
                const auto folder = chooser.getResult();
                if (folder.isDirectory())
                {
                    nstProcessor.setWeightsDirectory(folder.getFullPathName());
                    refreshWeightsStatus();
                }
            });
    };
    downloadWeights.onClick = []
    {
        constexpr auto base = "https://huggingface.co/stabilityai/stable-audio-3-optimized/resolve/main/MLX/";
        for (const auto* file : nst::modelFiles)
            juce::URL(juce::String(base) + file + "?download=true").launchInDefaultBrowser();
    };

    strength.onValueChange = [this] { strengthControl.refresh(); rememberGenerationOptions(); };
    steps.onValueChange = [this] { stepsControl.refresh(); rememberGenerationOptions(); };
    prompt.onTextChange = [this] { rememberGenerationOptions(); };
    cfg.onValueChange = [this]
    {
        cfgControl.refresh();
        rememberGuidanceOptions();
        updateGuidanceControls();
    };
    apg.onValueChange = [this]
    {
        apgControl.refresh();
        rememberGuidanceOptions();
    };
    negativePrompt.onTextChange = [this] { rememberGuidanceOptions(); };
    modeChoice.onChange = [this] { rememberModeOptions(); updateModeControls(); };
    monoSource.onChange = [this] { rememberModeOptions(); };
    seedLeft.onValueChange = [this] { seedLeftControl.refresh(); rememberModeOptions(); };
    seedRight.onValueChange = [this] { seedRightControl.refresh(); rememberModeOptions(); };
    centerGain.onValueChange = [this]
    {
        centerGainControl.refresh();
        nstProcessor.setCenterGainDb(centerGain.getValue());
    };
    randomize.onClick = [this]
    {
        auto& generator = juce::Random::getSystemRandom();
        const auto right = generator.nextInt(nst::maxSeed + 1);
        seedRight.setValue(right, juce::sendNotificationSync);
        if (modeChoice.getSelectedId() == 2)
        {
            auto left = generator.nextInt(nst::maxSeed + 1);
            if (left == right)
                left = (left + 1) % (nst::maxSeed + 1);
            seedLeft.setValue(left, juce::sendNotificationSync);
        }
        rememberModeOptions();
    };
    muteCenter.onClick = [this]
    {
        nstProcessor.setCenterMuted(muteCenter.getToggleState());
        soloCenter.setToggleState(nstProcessor.getSavedCenterSolo(), juce::dontSendNotification);
    };

    soloCenter.onClick = [this]
    {
        nstProcessor.setCenterSolo(soloCenter.getToggleState());
        muteCenter.setToggleState(nstProcessor.getSavedCenterMuted(), juce::dontSendNotification);
    };

    render.onClick = [this]
    {
        progressError.clear();
        const auto started = nstProcessor.renderTrack(strength.getValue(), static_cast<int>(steps.getValue()),
                               juce::roundToInt(seedLeft.getValue()), juce::roundToInt(seedRight.getValue()),
                               modeChoice.getSelectedId() == 2,
                               monoSource.getSelectedId() - 1,
                               prompt.getText(), cfg.getValue(), apg.getValue(),
                               negativePrompt.getText());
        if (! started && nstProcessor.getStatus() != "NO SIDE TO PROCESS")
            showProgressError(nstProcessor.getStatus());
        timerCallback();
    };
    stop.onClick = [this] { nstProcessor.cancelRender(); timerCallback(); };
    updateModeControls();
    rememberModeOptions();
    updateGuidanceControls();
    setResizable(false, false);
    constexpr int rowCount = 16;
    constexpr int editorHeight = 2 * nst::ui::gap
        + rowCount * nst::ui::controlHeight
        + (rowCount - 1) * nst::ui::gap;
    setSize(nst::ui::editorWidth, editorHeight);
    juce::Desktop::getInstance().addFocusChangeListener(this);
#if JUCE_MAC
    svgShortcut=nst::svg_export::installKeyboardShortcut(*this);
#endif
    nstProcessor.addChangeListener(this);
    startTimer(250);
    timerCallback();
}

Editor::~Editor()
{
    nstProcessor.removeChangeListener(this);
#if JUCE_MAC
    nst::svg_export::removeKeyboardShortcut(svgShortcut);
#endif
    if(shortcutFocus) shortcutFocus->removeKeyListener(this);
    juce::Desktop::getInstance().removeFocusChangeListener(this);
    nstProcessor.keyboardRouting.setTextEditing(false);
    stopTimer();
    setLookAndFeel(nullptr);
}

bool Editor::isSvgExportGesture(const juce::KeyPress& key)
{
    const auto mods=key.getModifiers();
    return mods.isCtrlDown() && mods.isAltDown() && mods.isShiftDown()
#if JUCE_MAC
        && !mods.isCommandDown()
#endif
        && (key.getKeyCode()=='e' || key.getKeyCode()=='E');
}
bool Editor::keyPressed(const juce::KeyPress& key)
{
    if(!isSvgExportGesture(key)) return false;
    nst::svg_export::chooseFile(*this); return true;
}

void Editor::paint(juce::Graphics& g)
{
    g.fillAll(nst::ui::black);
}

void Editor::mouseDown(const juce::MouseEvent&) {}

void Editor::resized()
{
    auto area = getLocalBounds().reduced(nst::ui::gap);
    int rowIndex = 0;
    const auto nextRow = [&area, &rowIndex]
    {
        if (rowIndex++ > 0)
            area.removeFromTop(nst::ui::gap);
        return area.removeFromTop(nst::ui::controlHeight);
    };
    const auto split = [] (juce::Rectangle<int> row,
                           juce::Component& label, juce::Component& value)
    {
        label.setBounds(row.removeFromLeft((row.getWidth() - nst::ui::gap) / 2));
        row.removeFromLeft(nst::ui::gap);
        value.setBounds(row);
    };
    auto firstRow = nextRow();
    infoButton.setBounds(firstRow.removeFromRight(nst::ui::iconControlSize));
    firstRow.removeFromRight(nst::ui::gap);
    moveHandle.setBounds(firstRow.removeFromRight(nst::ui::iconControlSize));
    firstRow.removeFromRight(nst::ui::gap);
    browseWeights.setBounds(firstRow.removeFromLeft(150));
    firstRow.removeFromLeft(nst::ui::gap);
    downloadWeights.setBounds(firstRow);
    weightsStatus.setBounds(nextRow());
    split(nextRow(), modeLabel, modeChoice);
    split(nextRow(), sourceLabel, monoSource);

    auto row = nextRow();
    centerGainControl.setBounds(row);
    const auto labelWidth = (row.getWidth() - nst::ui::gap) / 2;
    muteCenter.setBounds(row.getX() + labelWidth - 2 * nst::ui::iconControlSize - nst::ui::gap,
                         row.getY(), nst::ui::iconControlSize, nst::ui::iconControlSize);

    soloCenter.setBounds(row.getX() + labelWidth - nst::ui::iconControlSize, row.getY(),
                         nst::ui::iconControlSize, nst::ui::iconControlSize);

    strengthControl.setBounds(nextRow());
    stepsControl.setBounds(nextRow());
    cfgControl.setBounds(nextRow());
    apgControl.setBounds(nextRow());
    seedLeftControl.setBounds(nextRow());
    seedRightControl.setBounds(nextRow());
    randomize.setBounds(nextRow());
    split(nextRow(), promptLabel, prompt);
    split(nextRow(), negativePromptLabel, negativePrompt);
    auto actions = nextRow();
    // Give PROCESS room for its label while keeping all four actions together.
    render.setBounds(actions.removeFromLeft(128));
    actions.removeFromLeft(nst::ui::gap);
    stop.setBounds(actions.removeFromLeft(84));
    actions.removeFromLeft(nst::ui::gap);
    dragResult.setBounds(actions.removeFromLeft(84));
    actions.removeFromLeft(nst::ui::gap);
    saveResult.setBounds(actions);
    progressBar.setBounds(nextRow());
    if (infoPopup != nullptr)
        infoPopup->setBounds(getLocalBounds());
}

void Editor::saveResults()
{
    const auto count = nstProcessor.getExportableResultCount();
    if (count == 0 || nstProcessor.isRendering())
        return;
    const auto initial = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    resultChooser = std::make_unique<juce::FileChooser>(
        count == 1 ? "Save processed WAV" : "Choose folder for processed WAVs",
        count == 1 ? initial.getChildFile("NST.wav") : initial,
        count == 1 ? "*.wav" : juce::String());
    const auto flags = count == 1
        ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
            | juce::FileBrowserComponent::warnAboutOverwriting
        : juce::FileBrowserComponent::openMode
            | juce::FileBrowserComponent::canSelectDirectories;
    resultChooser->launchAsync(flags,
        [safeEditor = juce::Component::SafePointer<Editor>(this), count]
        (const juce::FileChooser& chooser)
        {
            if (safeEditor == nullptr)
                return;
            const auto destination = chooser.getResult();
            if (destination == juce::File())
                return;
            juce::StringArray files;
            const auto result = safeEditor->nstProcessor.exportResults(
                destination, count > 1, files);
            if (result.failed())
                safeEditor->showProgressError(result.getErrorMessage());
        });
}

void Editor::dragResults()
{
    if (nstProcessor.isRendering() || nstProcessor.getExportableResultCount() == 0)
        return;
    const auto directory = juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("NST_Drag_" + juce::Uuid().toString());
    if (! directory.createDirectory())
    {
        showProgressError("Could not prepare drag files");
        return;
    }
    juce::StringArray files;
    const auto result = nstProcessor.exportResults(directory, true, files);
    if (result.failed() || ! juce::DragAndDropContainer::performExternalDragDropOfFiles(
                               files, false, &dragResult))
    {
        directory.deleteRecursively();
        showProgressError(result.failed() ? result.getErrorMessage()
                                          : "Could not start the file drag");
    }
}

void Editor::showInfoPopup()
{
    if (infoPopup != nullptr)
        return;
    infoPopup = makeInfoPopup([safeEditor = juce::Component::SafePointer<Editor>(this)]
    {
        if (safeEditor != nullptr)
            safeEditor->closeInfoPopup();
    });
    addAndMakeVisible(*infoPopup);
    infoPopup->setBounds(getLocalBounds());
    infoPopup->toFront(true);
    infoPopup->grabKeyboardFocus();
}

void Editor::closeInfoPopup()
{
    infoPopup.reset();
    repaint();
}

void Editor::rememberGenerationOptions()
{
    nstProcessor.setGenerationOptions(strength.getValue(), juce::roundToInt(steps.getValue()), prompt.getText());
}

void Editor::rememberModeOptions()
{
    nstProcessor.setModeOptions(modeChoice.getSelectedId() == 2,
                                monoSource.getSelectedId() - 1,
                                juce::roundToInt(seedLeft.getValue()), juce::roundToInt(seedRight.getValue()));
}

void Editor::refreshWeightsStatus()
{
    weightsStatus.setText(nstProcessor.getWeightsStatusLine());
}

void Editor::rememberGuidanceOptions()
{
    nstProcessor.setGuidanceOptions(cfg.getValue(), apg.getValue(), negativePrompt.getText());
}

void Editor::updateGuidanceControls()
{
    const auto guidanceEnabled = std::abs(cfg.getValue() - 1.0) > 1.0e-6;
    apgControl.setEnabled(guidanceEnabled);
    apg.setEnabled(guidanceEnabled);
    negativePromptLabel.setEnabled(guidanceEnabled);
    negativePrompt.setEnabled(guidanceEnabled);
}

void Editor::updateModeControls()
{
    const auto dual = modeChoice.getSelectedId() == 2;
    sourceLabel.setEnabled(dual);
    monoSource.setEnabled(dual);
    seedLeftControl.setEnabled(dual);
    seedLeft.setEnabled(dual);
    muteCenter.setEnabled(dual);
    soloCenter.setEnabled(dual);
    centerGainControl.setEnabled(dual);
    centerGain.setEnabled(dual);
}

void Editor::globalFocusChanged(juce::Component* component)
{
    if(component!=shortcutFocus.getComponent())
    {
        if(shortcutFocus) shortcutFocus->removeKeyListener(this);
        shortcutFocus=nullptr;
        if(component!=nullptr && isParentOf(component)) { shortcutFocus=component; component->addKeyListener(this); }
    }
    const auto* textEditor = dynamic_cast<juce::TextEditor*>(component);
    nstProcessor.keyboardRouting.setTextEditing(textEditor != nullptr
        && isParentOf(textEditor) && ! textEditor->isReadOnly());
}

void Editor::showProgressError(const juce::String& message)
{
    progressError = message;
    timerCallback();
}

void Editor::changeListenerCallback(juce::ChangeBroadcaster*)
{
    restoreProcessorState();
}

void Editor::restoreProcessorState()
{
    // Discard drafts from the previous state before disabling controls can commit them.
    for (auto* control : std::array<nst::ui::ParameterControl*, 7> {
             &strengthControl, &stepsControl, &centerGainControl, &cfgControl, &apgControl,
             &seedLeftControl, &seedRightControl })
        for (auto* child : control->getChildren())
            if (auto* value = dynamic_cast<NumericValueBox*>(child)) value->hideEditor(true);
    prompt.cancelEditing();
    negativePrompt.cancelEditing();
    strength.setValue(nstProcessor.getSavedStrength(), juce::dontSendNotification);
    steps.setValue(nstProcessor.getSavedSteps(), juce::dontSendNotification);
    centerGain.setValue(nstProcessor.getSavedCenterGainDb(), juce::dontSendNotification);
    cfg.setValue(nstProcessor.getSavedCfg(), juce::dontSendNotification);
    apg.setValue(nstProcessor.getSavedApg(), juce::dontSendNotification);
    seedLeft.setValue(nstProcessor.getSavedSeedLeft(), juce::dontSendNotification);
    seedRight.setValue(nstProcessor.getSavedSeedRight(), juce::dontSendNotification);
    modeChoice.setSelectedId(nstProcessor.getSavedDualMode() ? 2 : 1, juce::dontSendNotification);
    monoSource.setSelectedId(nstProcessor.getSavedMonoSource() + 1, juce::dontSendNotification);
    muteCenter.setToggleState(nstProcessor.getSavedCenterMuted(), juce::dontSendNotification);
    soloCenter.setToggleState(nstProcessor.getSavedCenterSolo(), juce::dontSendNotification);
    prompt.setText(nstProcessor.getSavedPrompt(), false);
    negativePrompt.setText(nstProcessor.getSavedNegativePrompt(), false);
    updateModeControls();
    updateGuidanceControls();
    refreshWeightsStatus();
    timerCallback();
    repaint();
}

void Editor::timerCallback()
{
    globalFocusChanged(juce::Component::getCurrentlyFocusedComponent());
    for (auto* control : std::array<nst::ui::ParameterControl*, 7> {
             &strengthControl, &stepsControl, &centerGainControl, &cfgControl, &apgControl, &seedLeftControl, &seedRightControl })
        control->refresh();
   
    progressValue = nstProcessor.getProgressPercent() / 100.0;
    auto progressText = juce::String(nstProcessor.getProgressPercent()) + "%";
    if (! nstProcessor.isRendering() && nstProcessor.getCompletedRenderSeconds() >= 0.0)
    {
        const auto seconds = static_cast<juce::int64>(nstProcessor.getCompletedRenderSeconds());
        progressText += " | " + juce::String(seconds / 3600).paddedLeft('0', 2)
            + ":" + juce::String((seconds / 60) % 60).paddedLeft('0', 2)
            + ":" + juce::String(seconds % 60).paddedLeft('0', 2);
    }
    if (! nstProcessor.isRendering() && nstProcessor.getStatus() == "NO SIDE TO PROCESS")
        progressText = "NO SIDE TO PROCESS";
    else if (nstProcessor.getCompletedRenderSeconds() >= 0.0 && nstProcessor.getSkippedSideItemCount() > 0)
        progressText += " | SKIP " + juce::String(nstProcessor.getSkippedSideItemCount());
    const auto error = progressError.isNotEmpty() ? progressError
                       : nstProcessor.hasRenderError() ? nstProcessor.getStatus() : juce::String();
    if (error.isNotEmpty())
        progressText = "ERROR: " + error.upToFirstOccurrenceOf("\n", false, false);
    progressBar.setTooltip(error.isNotEmpty() ? error : nstProcessor.getStatus());
    progressBar.setTextToDisplay(progressText);
    if (error.isNotEmpty())
        progressBar.repaint();
    if (++weightsStatusTick >= 4)
    {
        weightsStatusTick = 0;
        refreshWeightsStatus();
    }
    render.setEnabled(! nstProcessor.isRendering());
    stop.setEnabled(nstProcessor.isRendering());
    randomize.setEnabled(! nstProcessor.isRendering());
    browseWeights.setEnabled(! nstProcessor.isRendering());
    const auto canExport = ! nstProcessor.isRendering()
        && nstProcessor.getExportableResultCount() > 0;
    dragResult.setEnabled(canExport);
    saveResult.setEnabled(canExport);
}

void Editor::paintOverChildren(juce::Graphics& g)
{
    NumericValueBox::paintRangeIndicators(g,*this);
}
