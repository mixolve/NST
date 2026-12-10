#include "ui/Buttons.h"
#include "ui/Style.h"

namespace nst::ui
{
InlineActionButton::InlineActionButton(const juce::String& text, bool keepSelectionVisibleIn)
    : juce::TextButton(text), keepSelectionVisible(keepSelectionVisibleIn)
{
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
}

void InlineActionButton::paintButton(juce::Graphics& g, bool highlighted, bool down)
{
    const auto selected = getToggleState();
    const auto showSelection = keepSelectionVisible && selected;
    const auto inverted = hover.isReady(isEnabled() && highlighted && !down && !showSelection);
    paintInlineAction(g, getLocalBounds(), getButtonText(), isEnabled() || showSelection,
                      down || selected, inverted && !showSelection);
}

RailButton::RailButton(const juce::String& text, Mode mode)
    : juce::TextButton(text)
{
    setClickingTogglesState(mode == Mode::toggle);
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
}

void RailButton::setBottomControl(juce::Component& control)
{
    if (bottomControl != nullptr)
        removeChildComponent(bottomControl.getComponent());
    bottomControl = &control;
    reserveBottomStrip();
    addAndMakeVisible(control);
    resized();
}

bool RailButton::hitTest(int x, int y)
{
    return !tileRailBounds(getLocalBounds()).contains(x, y) && juce::TextButton::hitTest(x, y);
}

void RailButton::resized()
{
    if (bottomControl != nullptr)
        bottomControl->setBounds(tileBottomActionBounds(getLocalBounds()));
}

void RailButton::paintButton(juce::Graphics& g, bool highlighted, bool down)
{
    const auto enabled = isEnabled();
    const auto pressed = enabled && down;
    const auto bounds = getLocalBounds();
    const auto rail = tileRailBounds(bounds);
    const auto caption = tileCaptionBounds(bounds, true, hasBottomStrip);
    const auto marker = tileMarkerBounds(rail, getToggleState() ? 1.0 : 0.0);
    const auto pointer = getLocalPoint(nullptr, juce::Desktop::getMousePosition());
    const auto hovered = hover.isReady(enabled && highlighted && caption.contains(pointer));

    paintTileFrame(g, bounds);
    paintTileRail(g, rail, marker, enabled);
    g.setColour(tileCaptionFill(enabled, pressed, hovered));
    g.fillRect(caption);
    g.setColour(tileCaptionInk(enabled, pressed, hovered));
    if (drawTileCaption(g, getButtonText(), caption))
        scheduleMarqueeRepaint(*this, marqueePending);
}

void RailButton::mouseMove(const juce::MouseEvent& event)
{
    juce::TextButton::mouseMove(event);
    repaint();
}

ActionTile::ActionTile(const juce::String& title, const juce::String& bottomTitle)
    : primary(title), secondary(bottomTitle)
{
    setName(title);
    setInterceptsMouseClicks(false, true);
    primary.reserveBottomStrip();
    addAndMakeVisible(primary);
    addAndMakeVisible(secondary);
}

void ActionTile::resized()
{
    primary.setBounds(getLocalBounds());
    secondary.setBounds(tileBottomActionBounds(getLocalBounds()));
}
}
