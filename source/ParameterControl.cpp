#include "ParameterControl.h"

#include <cmath>
#include <BinaryData.h>

namespace nst::ui
{
class ParameterControl::ResetTitleButton::DismissListener final : public juce::MouseListener
{
public:
    explicit DismissListener(ResetTitleButton& button) : owner(button) {}
    void mouseDown(const juce::MouseEvent& event) override
    {
        if (event.eventComponent != &owner)
            owner.restoreTitle();
    }
private:
    ResetTitleButton& owner;
};

ParameterControl::ResetTitleButton::ResetTitleButton()
    : resetIcon(loadTablerIcon("refresh",iconGlyphSize))
{
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(false);
}

ParameterControl::ResetTitleButton::~ResetTitleButton()
{
    restoreTitle();
}

void ParameterControl::ResetTitleButton::paintButton(juce::Graphics& g, bool hovered, bool down)
{
    ControlAppearance style(isEnabled() && (confirmationFlash || getToggleState()),
        hover.amount(isEnabled() && (confirming || hovered || down || isMouseHovering(*this))));
    style.paint(g,getLocalBounds());
    if(!promptActive) {
        g.setFont(font());g.setColour(isEnabled()?style.contentColour():light);
        if(drawLoopingText(g,uppercaseText(getButtonText()),getLocalBounds().reduced(gap,0),font(),juce::Justification::centredLeft))
            scheduleMarqueeRepaint(*this,marqueePending);
        return;
    }
    if(resetIcon.isValid()) {
        juce::DrawableImage icon;icon.setImage(resetIcon);icon.setOverlayColour(style.contentColour());
        icon.drawWithin(g,getLocalBounds().withSizeKeepingCentre(int(iconGlyphSize),int(iconGlyphSize)).toFloat(),juce::RectanglePlacement::centred,1.0f);
    }
}


void ParameterControl::ResetTitleButton::mouseDown(const juce::MouseEvent& event)
{
    if (! isEnabled() || ! event.mods.isLeftButtonDown())
        return;
    pointerDown = true;
    gestureCancelled = false;
    confirming = promptActive;
    if (! promptActive)
    {
        originalTitle = getButtonText();
        if(!event.mods.isAnyModifierKeyDown()) startTimer(500);
    }
    setState(juce::Button::buttonDown);
}

void ParameterControl::ResetTitleButton::mouseDrag(const juce::MouseEvent& event)
{
    if (event.getDistanceFromDragStart() >= 4 || ! getLocalBounds().contains(event.getPosition()))
    {
        stopTimer();
        gestureCancelled = true;
        confirming = false;
        setState(juce::Button::buttonNormal);
    }
}

void ParameterControl::ResetTitleButton::mouseExit(const juce::MouseEvent& event)
{
    if (pointerDown)
    {
        stopTimer();
        gestureCancelled = true;
        confirming = false;
    }
    juce::TextButton::mouseExit(event);
}

void ParameterControl::ResetTitleButton::mouseUp(const juce::MouseEvent& event)
{
    stopTimer();
    const bool inside = getLocalBounds().contains(event.getPosition());
    const bool clicked = pointerDown && ! gestureCancelled && inside;
    pointerDown = false;
    setState(juce::Button::buttonNormal);
    if (consumeInitialRelease)
    {
        consumeInitialRelease = false;
        if (! inside || gestureCancelled)
            restoreTitle();
        return;
    }
    if (promptActive)
    {
        const bool reset = clicked && confirming;
        restoreTitle();
        if (reset && onReset)
        {
            onReset(); confirmationFlash=true; repaint();
            juce::Timer::callAfterDelay(500,[safe=juce::Component::SafePointer<ResetTitleButton>(this)] {
                if(safe) { safe->confirmationFlash=false; safe->repaint(); }
            });
        }
        return;
    }
    if (clicked && onClick)
        onClick();
}

bool ParameterControl::ResetTitleButton::keyPressed(const juce::KeyPress& key)
{
    if (promptActive && key == juce::KeyPress::escapeKey)
    {
        restoreTitle();
        return true;
    }
    return juce::TextButton::keyPressed(key);
}

void ParameterControl::ResetTitleButton::enablementChanged()
{
    if (! isEnabled())
        restoreTitle();
    juce::TextButton::enablementChanged();
}

void ParameterControl::ResetTitleButton::timerCallback()
{
    stopTimer();
    if (! isEnabled() || ! pointerDown || gestureCancelled)
        return;
    promptActive = true;
    consumeInitialRelease = true;
    setButtonText("Reset");
    setTooltip("Click to reset; Escape cancels");
    dismissListener = std::make_unique<DismissListener>(*this);
    juce::Desktop::getInstance().addGlobalMouseListener(dismissListener.get());
    if (isShowing())
        grabKeyboardFocus();
    repaint();
}

void ParameterControl::ResetTitleButton::restoreTitle()
{
    stopTimer();
    if (dismissListener != nullptr)
        juce::Desktop::getInstance().removeGlobalMouseListener(dismissListener.get());
    dismissListener.reset();
    if (promptActive)
        setButtonText(originalTitle);
    promptActive = pointerDown = gestureCancelled = consumeInitialRelease = confirming = false;
    setTooltip({});
    repaint();
}

ParameterControl::ParameterControl(const juce::String& name, juce::Slider& sliderIn,
                                   double resetValueIn,
                                   int trailingInset)
    : slider(sliderIn),
      titleTrailingInset(trailingInset), resetValue(resetValueIn), value(sliderIn)
{
    setName(name);
    slider.setName(name);
    setInterceptsMouseClicks(false, true);
    title.setButtonText(name);
    title.getProperties().set("nstParameterTitle", true);
    title.onReset = [this]
    {
        slider.setValue(resetValue, juce::sendNotificationSync);
        refresh();
    };
    addAndMakeVisible(title);
    addAndMakeVisible(value);
    refresh();
}

void ParameterControl::resized()
{
    auto row = getLocalBounds().withHeight(controlHeight);
    auto titleArea = row.removeFromLeft((row.getWidth() - gap) / 2);
    titleArea.removeFromRight(titleTrailingInset);
    title.setBounds(titleArea);
    row.removeFromLeft(gap);
    value.setBounds(row);
}

void ParameterControl::refresh()
{
    value.repaint();
}

void ParameterControl::enablementChanged() { value.setInteractionEnabled(isEnabled()); }
}
