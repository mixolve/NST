#include "Editor.h"
#include "SvgExport.h"
#include "ModelFiles.h"

#include <array>
#include <cmath>
#include <initializer_list>

namespace
{
const juce::Rectangle<int> editorLayoutBounds { nst::ui::editorWidth, nst::ui::editorHeight };

juce::String seedText(int value)
{
    return juce::String::formatted("%05d", juce::jlimit(0, nst::maxSeed, value));
}

void placeTiles(juce::Component& parent, std::initializer_list<juce::Component*> controls)
{
    using namespace nst::ui;
    auto x = 0;
    for (auto* control : controls)
    {
        parent.addAndMakeVisible(*control);
        control->setBounds(x, 0, tileSize, tileSize);
        x += tileStep;
    }
}
}

Editor::Editor(Processor& p)
    : juce::AudioProcessorEditor(&p),
      juce::AudioProcessorEditorARAExtension(&p), nstProcessor(p)
{
    setLookAndFeel(&theme);
    setMouseClickGrabsKeyboardFocus(false);

    modeChoice.setName("mode-value");
    monoSource.setName("center-source-value");
    prompt.setName("prompt-value");
    negativePrompt.setName("prompt-negative-value");
    statusLine.setName("weights-status");
    progressBar.setName("progress");
    progressBar.setInterceptsMouseClicks(false, false);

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
    centerGain.setRange(nst::minCenterGainDb, nst::maxCenterGainDb, 0.5);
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
    modeChoice.setSelectedIndex(nstProcessor.getSavedDualMode() ? 1 : 0, juce::dontSendNotification);
    monoSource.setSelectedIndex(nstProcessor.getSavedMonoSource(), juce::dontSendNotification);
    muteCenter.setClickingTogglesState(true);
    muteCenter.setToggleState(nstProcessor.getSavedCenterMuted(), juce::dontSendNotification);
    centerGainControl.setBottomControl(muteCenter);
    soloCenter.setToggleState(nstProcessor.getSavedCenterSolo(), juce::dontSendNotification);
    soloCenter.setName("CENTER-SOLO");
    prompt.setText(nstProcessor.getSavedPrompt());
    negativePrompt.setText(nstProcessor.getSavedNegativePrompt(), false);
    refreshWeightsStatus();

    mainRow.setName("main-row");
    processRow.setName("process-row");
    actionsRow.setName("actions-row");
    promptsRow.setName("prompts-row");
    placeTiles(mainRow, { &modeChoice, &monoSource, &centerGainControl, &soloCenter, &seedLeftControl });
    placeTiles(processRow, { &strengthControl, &stepsControl, &cfgControl, &apgControl, &seedRightControl });
    placeTiles(actionsRow, { &loadWeights, &start, &progressBar, &saveResult, &aboutButton });
    promptsRow.addAndMakeVisible(prompt);
    promptsRow.addAndMakeVisible(negativePrompt);
    addAndMakeVisible(mainRow);
    addAndMakeVisible(processRow);
    addAndMakeVisible(actionsRow);
    addAndMakeVisible(promptsRow);
    addAndMakeVisible(windowMoveArea);
    addAndMakeVisible(statusLine);

    aboutButton.setName("info");
    aboutButton.onClick = [this] { showInfoPopup(); };
    saveResult.setBottomControl(dragResult);
    dragResult.onBeginDrag = [this] { dragResults(); };
    saveResult.onClick = [this] { saveResults(); };

    loadWeights.primary.onClick = [this]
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
    loadWeights.secondary.setTooltip("Download SA3 weights");
    loadWeights.secondary.onClick = []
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
    seedLeftControl.setRandomAction([this] { randomizeSeed(seedLeft, seedRight); });
    seedRightControl.setRandomAction([this] { randomizeSeed(seedRight, seedLeft); });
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

    start.primary.onClick = [this]
    {
        if (!nstProcessor.isBoundToARA() || !nstProcessor.hasAraAudioRegions())
        {
            timerCallback();
            return;
        }

        progressError.clear();
        const auto started = nstProcessor.renderTrack(strength.getValue(), static_cast<int>(steps.getValue()),
                               juce::roundToInt(seedLeft.getValue()), juce::roundToInt(seedRight.getValue()),
                               modeChoice.getSelectedIndex() == 1,
                               monoSource.getSelectedIndex(),
                               prompt.getText(), cfg.getValue(), apg.getValue(),
                               negativePrompt.getText());
        if (! started && nstProcessor.getStatus() != "NO SIDE TO PROCESS")
            showProgressError(nstProcessor.getStatus());
        timerCallback();
    };
    start.secondary.onClick = [this] { nstProcessor.cancelRender(); timerCallback(); };
    describeControls();
    updateModeControls();
    rememberModeOptions();
    updateGuidanceControls();
    setResizable(false, false);
    setSize(nst::ui::editorWidth, nst::ui::editorHeight);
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
    g.fillAll(nst::ui::panelBackground);
}

void Editor::paintOverChildren(juce::Graphics& g)
{
    g.setColour(nst::ui::background);
    g.drawRect(getLocalBounds(), nst::ui::lineWidth);
    controlHelp.paint(g);
}

void Editor::resized()
{
    using namespace nst::ui;
    windowMoveArea.setBounds(getLocalBounds().withHeight(windowMoveHeight));

    // The host can allocate a larger view than the control grid.
    auto area = editorLayoutBounds.withTrimmedTop(windowMoveHeight).reduced(gap, 0);
    statusLine.setBounds(area.removeFromTop(readoutHeight));
    controlHelp.setBounds(statusLine.getBounds());
    area.removeFromTop(gap);
    mainRow.setBounds(area.removeFromTop(tileSize));
    area.removeFromTop(gap);
    processRow.setBounds(area.removeFromTop(tileSize));
    area.removeFromTop(gap);
    actionsRow.setBounds(area.removeFromTop(tileSize));
    area.removeFromTop(gap);
    promptsRow.setBounds(area.removeFromTop(tileSize));
    auto promptArea = promptsRow.getLocalBounds();
    prompt.setBounds(promptArea.removeFromLeft((promptArea.getWidth() - gap) / 2));
    promptArea.removeFromLeft(gap);
    negativePrompt.setBounds(promptArea);

    if (infoPopup != nullptr)
        infoPopup->setBounds(aboutBounds());
}

juce::Rectangle<int> Editor::aboutBounds() const
{
    return editorLayoutBounds.withTrimmedTop(statusLine.getY());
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

void Editor::randomizeSeed(juce::Slider& seed, const juce::Slider& other)
{
    if (nstProcessor.isRendering() || !seed.isEnabled())
        return;

    const auto current = juce::roundToInt(seed.getValue());
    const auto paired = modeChoice.getSelectedIndex() == 1 ? juce::roundToInt(other.getValue()) : current;
    const auto low = juce::jmin(current, paired);
    const auto high = juce::jmax(current, paired);
    auto next = juce::Random::getSystemRandom().nextInt(nst::maxSeed - (low != high ? 1 : 0));
    if (next >= low) ++next;
    if (low != high && next >= high) ++next;

    juce::Slider::ScopedDragNotification gesture(seed);
    seed.setValue(next, juce::sendNotificationSync);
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
    infoPopup->setBounds(aboutBounds());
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
    nstProcessor.setModeOptions(modeChoice.getSelectedIndex() == 1,
                                monoSource.getSelectedIndex(),
                                juce::roundToInt(seedLeft.getValue()), juce::roundToInt(seedRight.getValue()));
}

void Editor::refreshWeightsStatus()
{
    weightsStatusText = nstProcessor.getWeightsStatusLine();
}

void Editor::describeControls()
{
    using nst::ui::ControlHelp;
    ControlHelp::describe(windowMoveArea, "WINDOW. DRAG TO MOVE THE FLOATING PLUGIN WINDOW.");
    ControlHelp::describe(statusLine, "STATUS. SHOWS WEIGHT AVAILABILITY, ARA MESSAGES AND RENDER DIAGNOSTICS.");
    ControlHelp::describe(loadWeights.primary, "LOAD WEIGHTS. SELECTS THE FOLDER CONTAINING THE SA3 MEDIUM MODEL FILES.");
    ControlHelp::describe(loadWeights.secondary, "DOWNLOAD. OPENS THE REQUIRED MODEL FILES ON HUGGING FACE.");
    ControlHelp::describe(modeChoice, "MODE. CLICK TO SWITCH BETWEEN SOURCE L + R AND CENTER + L/R.");
    ControlHelp::describe(monoSource, "CENTER SOURCE. SELECTS LEFT, RIGHT, MID OR SIDE AS THE CENTER SIGNAL. CLICK OR DRAG TO CHANGE IT.");
    ControlHelp::describe(centerGainControl, "CENTER GAIN. ADJUSTS THE CENTER LEVEL FROM -64 TO +64 DB. DRAG OR CLICK TO EDIT.");
    ControlHelp::describe(muteCenter, "MUTE. SILENCES THE CENTER SIGNAL. CLICK AGAIN TO RESTORE IT.");
    ControlHelp::describe(soloCenter, "CENTER SOLO. LISTENS TO THE CENTER SIGNAL ON ITS OWN.");
    ControlHelp::describe(aboutButton, "ABOUT. OPENS PLUGIN INFORMATION AND THIRD-PARTY LICENCES.");
    ControlHelp::describe(strengthControl, "STRENGTH. CONTROLS HOW MUCH SA3 ALTERS THE SOURCE. DRAG OR CLICK TO EDIT.");
    ControlHelp::describe(stepsControl, "STEPS. SETS THE NUMBER OF GENERATION STEPS. DRAG OR CLICK TO EDIT.");
    ControlHelp::describe(cfgControl, "CFG. ADJUSTS HOW STRONGLY GENERATION FOLLOWS THE PROMPT. 1 DISABLES GUIDANCE.");
    ControlHelp::describe(apgControl, "APG. SETS ADAPTIVE PROJECTED GUIDANCE. APG IS APPLIED WHEN CFG IS ABOVE 1.");
    ControlHelp::describe(seedLeftControl, "SEED L. SETS THE RANDOM SEED FOR THE GENERATED LEFT CHANNEL. AVAILABLE IN CENTER + L/R.");
    ControlHelp::describe(seedRightControl, "SEED R. SETS THE RANDOM SEED FOR THE GENERATED RIGHT CHANNEL.");
    ControlHelp::describe(start.primary, "START. PROCESSES THE AVAILABLE ARA AUDIO WITH THE LOADED WEIGHTS.");
    ControlHelp::describe(start.secondary, "STOP. CANCELS THE CURRENT RENDER.");
    ControlHelp::describe(progressBar, "PROGRESS. THE TOP NUMBER SHOWS 00-99. THE LOWER LINE SHOWS THE CURRENT ITEM AND TOTAL.");
    ControlHelp::describe(saveResult, "SAVE. EXPORTS THE PROCESSED AUDIO AS WAV.");
    ControlHelp::describe(dragResult, "DRAG. DRAG THE PROCESSED WAV FILES ONTO A TRACK OR INTO A FOLDER.");
    ControlHelp::describe(prompt, "PROMPT. DESCRIBES THE SOUND TO GENERATE. CLICK TO EDIT. HOLD TO RESET.");
    ControlHelp::describe(negativePrompt, "PROMPT NEGATIVE. DESCRIBES SOUNDS TO AVOID. REQUIRES GUIDANCE.");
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
    negativePrompt.setEnabled(guidanceEnabled);
}

void Editor::updateModeControls()
{
    const auto dual = modeChoice.getSelectedIndex() == 1;

    monoSource.setEnabled(dual);
    seedLeftControl.setEnabled(dual);
    seedLeft.setEnabled(dual);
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
    modeChoice.setSelectedIndex(nstProcessor.getSavedDualMode() ? 1 : 0, juce::dontSendNotification);
    monoSource.setSelectedIndex(nstProcessor.getSavedMonoSource(), juce::dontSendNotification);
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
   
    const auto araBound = nstProcessor.isBoundToARA();
    const auto hasAraRegions = araBound && nstProcessor.hasAraAudioRegions();
    const auto rendering = nstProcessor.isRendering();
    const auto percent = rendering ? juce::jlimit(0, 99, nstProcessor.getProgressPercent()) : 0;
    const auto completedSeconds = nstProcessor.getCompletedRenderSeconds();
    const auto processorStatus = nstProcessor.getStatus();
    progressValue = percent / 100.0;

    auto progressReadout = juce::String(percent).paddedLeft('0', 2);
    if (const auto item = nstProcessor.getActiveRenderItem())
        progressReadout << '\n' << static_cast<juce::int64>(item->current)
                        << '/' << static_cast<juce::int64>(item->total);
    progressBar.setTextToDisplay(progressReadout);

    juce::StringArray statusParts;
    const auto showRenderStatus = araBound && (hasAraRegions || rendering);
    const auto error = progressError.isNotEmpty() ? progressError
                       : nstProcessor.hasRenderError() ? processorStatus : juce::String();
    if (!showRenderStatus)
        statusParts.add(araBound ? "NO ARA AUDIO REGIONS" : "NOT AN ARA TRACK");
    else if (error.isNotEmpty())
        statusParts.add("ERROR: " + error);
    else
    {
        if (!rendering && completedSeconds >= 0.0)
        {
            const auto seconds = static_cast<juce::int64>(completedSeconds);
            statusParts.add(juce::String(seconds / 3600).paddedLeft('0', 2)
                + ":" + juce::String((seconds / 60) % 60).paddedLeft('0', 2)
                + ":" + juce::String(seconds % 60).paddedLeft('0', 2));
        }
        if (completedSeconds >= 0.0 && nstProcessor.getSkippedSideItemCount() > 0)
            statusParts.add("SKIP " + juce::String(nstProcessor.getSkippedSideItemCount()));
        if (processorStatus.isNotEmpty() && (rendering || completedSeconds >= 0.0
            || processorStatus == "NO SIDE TO PROCESS" || processorStatus == "Render stopped"))
            statusParts.add(processorStatus);
    }

    if (++weightsStatusTick >= 4)
    {
        weightsStatusTick = 0;
        refreshWeightsStatus();
    }

    statusParts.add(weightsStatusText);
    const auto status = statusParts.joinIntoString(" | ");
    statusLine.setText(status.replaceCharacters("\r\n", "  "));
    const auto showProcessorDetails = showRenderStatus && error.isEmpty() && processorStatus.isNotEmpty()
        && !statusParts.contains(processorStatus);
    statusLine.setTooltip(showProcessorDetails ? status + "\n" + processorStatus : status);

    start.primary.setEnabled(hasAraRegions && !rendering);
    start.secondary.setEnabled(rendering);
    seedLeftControl.setRandomActionEnabled(!rendering);
    seedRightControl.setRandomActionEnabled(!rendering);
    loadWeights.primary.setEnabled(!rendering);
    const auto canExport = ! nstProcessor.isRendering()
        && nstProcessor.getExportableResultCount() > 0;
    saveResult.setEnabled(canExport);
}
