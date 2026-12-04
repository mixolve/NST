#include "ui/ResultDrag.h"
#include "ui/Style.h"

namespace nst::ui
{
ResultDragField::ResultDragField()
{
    setName("Drag");
    setMouseClickGrabsKeyboardFocus(false);
    enablementChanged();
}

void ResultDragField::paint(juce::Graphics& g)
{
    const auto inverted = hover.amount(isEnabled() && isMouseHovering(*this)) > 0.5f;
    paintInlineAction(g, getLocalBounds(), "DRAG", isEnabled(), false, inverted);
}

void ResultDragField::enablementChanged()
{
    if (!isEnabled()) armed = false;
    setMouseCursor(isEnabled() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

void ResultDragField::mouseDown(const juce::MouseEvent& event)
{
    armed = isEnabled() && event.mods.isLeftButtonDown() && !event.mods.isPopupMenu();
}

void ResultDragField::mouseDrag(const juce::MouseEvent& event)
{
    if (!armed || event.getDistanceFromDragStart() < 4) return;

    armed = false;
    if (onBeginDrag) onBeginDrag();
}

void ResultDragField::mouseUp(const juce::MouseEvent&)
{
    armed = false;
}
}
