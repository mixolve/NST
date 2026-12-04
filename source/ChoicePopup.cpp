#include "ChoicePopup.h"
#include "ControlHelp.h"
#include "PopupListStyle.h"

ChoicePopup::ChoicePopup(juce::Rectangle<int> anchorBoundsIn,
                                 juce::StringArray choicesIn,
                                 std::vector<bool> enabledChoices,
                                 const int initialSelection,
                                 std::function<void(int)> selectCallback,
                                 std::function<void()> closeCallback)
    : anchorBounds(anchorBoundsIn),
      choices(std::move(choicesIn)),
      onSelect(std::move(selectCallback)),
      onClose(std::move(closeCallback))
{
    setOpaque(false);
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
    setInterceptsMouseClicks(true, true);
    nst::ui::ControlHelp::setScope(*this);
    this->selectedIndex = initialSelection;
    getProperties().set("preserveUnderlyingHover", true);
    choiceViewport.setViewedComponent(&choiceContent, false);
    choiceViewport.setScrollBarThickness(0);
    choiceViewport.onWheel = [this](const juce::MouseEvent& e, const juce::MouseWheelDetails& w) { mouseWheelMove(e, w); };
    choiceViewport.setScrollBarsShown(false, false);
    choiceViewport.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::never);
    choiceViewport.setWantsKeyboardFocus(false);
    choiceViewport.setMouseClickGrabsKeyboardFocus(false);
    revealClip.addAndMakeVisible(choiceViewport);
    revealClip.setInterceptsMouseClicks(false, true);
    addAndMakeVisible(revealClip);
    reveal.onUpdate = [this]
    {
        updateReveal();
        repaint();
        if (closing && !reveal.isRunning()) completeClose();
    };
    choiceButtons.reserve(static_cast<size_t>(choices.size()));

    for (int index = 0; index < choices.size(); ++index)
    {
        auto button = std::make_unique<ChoiceButton>(choices[index]);
        if (choices[index] == "COPY")
            nst::ui::ControlHelp::describe(*button, "COPY. COPIES THE SELECTED TEXT TO THE CLIPBOARD.");
        else if (choices[index] == "PASTE")
            nst::ui::ControlHelp::describe(*button, "PASTE. INSERTS THE CLIPBOARD TEXT.");
        const auto enabled = enabledChoices.empty()
            || (static_cast<size_t>(index) < enabledChoices.size()
                && enabledChoices[static_cast<size_t>(index)]);
        button->setToggleState(index == initialSelection,
                               juce::dontSendNotification);
        button->setEnabled(enabled);
        button->onClick = [this, index] { choose(index); };
        choiceContent.addAndMakeVisible(*button);
        choiceButtons.push_back(std::move(button));
    }
}

void ChoicePopup::paintOverChildren(juce::Graphics& graphics)
{
    juce::Graphics::ScopedSaveState saved(graphics);
    graphics.reduceClipRegion(revealClip.getBounds());
    graphics.setColour(nst::ui::light);
    popup_list::paintFrame(graphics,panelBounds.toFloat());
    for(size_t index=1;index<choiceButtons.size();++index) {
        const auto row=getLocalArea(&choiceContent,choiceButtons[index]->getBounds());
        if(!row.isEmpty()) popup_list::fillLine(graphics,float(panelBounds.getX()),
            float(row.getY())-popup_list::lineThickness,float(panelBounds.getRight()),float(row.getY()));
    }

}

void ChoicePopup::resized()
{
    const auto itemCount = static_cast<int>(choiceButtons.size());
    const auto contentHeight = itemCount * nst::ui::controlHeight;
    auto preferredWidth = anchorBounds.getWidth();
    for (const auto& choice : choices)
        preferredWidth = std::max(preferredWidth, 2 * nst::ui::gap
            + nst::ui::getTextPixelWidth(nst::ui::font(), nst::ui::uppercaseText(choice)));
    const auto panelWidth = std::max(1, std::min(preferredWidth,
        getWidth() - nst::ui::gap * 2));
    const auto visibleRows = std::min(itemCount, std::max(0,
        (getHeight() - nst::ui::gap * 2) / nst::ui::controlHeight));
    const auto panelHeight = visibleRows * nst::ui::controlHeight;
    panelBounds = juce::Rectangle<int>(panelWidth, std::max(1, panelHeight));
    const auto selected = juce::jlimit(0, juce::jmax(0, itemCount - 1), selectedIndex);
    panelBounds.setPosition(anchorBounds.getCentreX() - panelWidth / 2, anchorBounds.getCentreY()
        - selected * nst::ui::controlHeight - nst::ui::controlHeight / 2);
    panelBounds = panelBounds.constrainedWithin(getLocalBounds().reduced(nst::ui::gap));
    choiceContent.setSize(panelBounds.getWidth(), contentHeight);
    choiceViewport.setBounds(panelBounds.withPosition(0, 0));
    auto rows = choiceContent.getLocalBounds();
    for (auto& button : choiceButtons)
        button->setBounds(rows.removeFromTop(nst::ui::controlHeight));
    if (!animationStarted)
        choiceViewport.setViewPosition(0, juce::jlimit(0, juce::jmax(0, contentHeight - panelHeight),
            selected * nst::ui::controlHeight - std::max(0, visibleRows - 1) / 2 * nst::ui::controlHeight));

    if (!animationStarted && !panelBounds.isEmpty())
    {
        animationStarted = true;
        reveal.setExpanded(true);
    }
    updateReveal();
}

void ChoicePopup::updateReveal()
{
    const auto height = juce::roundToInt(panelBounds.getHeight() * reveal.value());
    auto visible = panelBounds.withHeight(height);
    visible.setCentre(panelBounds.getCentre());
    revealClip.setBounds(visible);
    choiceViewport.setBounds(panelBounds.translated(-visible.getX(), -visible.getY()));
}

void ChoicePopup::mouseDown(const juce::MouseEvent& event)
{
    if (!revealClip.getBounds().contains(event.getPosition())) close();
}

void ChoicePopup::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    if (!panelBounds.contains(event.getEventRelativeTo(this).getPosition())) return;
    const auto delta = wheel.isReversed ? wheel.deltaY : -wheel.deltaY;
    scrollRemainder += delta * (wheel.isSmooth ? 220.0f : 48.0f) / nst::ui::controlHeight;
    const auto rows = static_cast<int>(scrollRemainder);
    if (rows == 0) return;
    scrollRemainder -= static_cast<float>(rows);
    const auto maximum = std::max(0, choiceContent.getHeight() - choiceViewport.getHeight());
    choiceViewport.setViewPosition(0, juce::jlimit(0, maximum,
        choiceViewport.getViewPositionY() / nst::ui::controlHeight * nst::ui::controlHeight
            + rows * nst::ui::controlHeight));
}

void ChoicePopup::choose(const int index)
{
    if (closing) return;
    pendingChoice = index;
    close();
}

void ChoicePopup::close()
{
    if (closing) return;
    closing = true;
    reveal.setExpanded(false);
    if (!reveal.isRunning()) completeClose();
}

void ChoicePopup::completeClose()
{
    if (closePosted) return;
    closePosted = true;
    auto selectCallback = std::move(onSelect);
    auto closeCallback = std::move(onClose);
    const auto index = pendingChoice;
    juce::MessageManager::callAsync([index, select = std::move(selectCallback),
                                     closePrompt = std::move(closeCallback)]() mutable
    {
        if (closePrompt) closePrompt();
        if (index >= 0 && select) select(index);
    });
}

