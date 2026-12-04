#include "ui/Choice.h"
#include "ui/Style.h"

namespace nst::ui
{
ChoiceControl::ChoiceControl(juce::String titleIn, juce::StringArray itemsIn)
    : title(std::move(titleIn)), items(std::move(itemsIn))
{
    jassert(items.size() > 1);
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
    slider.setRange(0, items.size() - 1, 1);
    slider.onValueChange = [this]
    {
        repaint();
        if (onChange) onChange();
    };
}

int ChoiceControl::getSelectedIndex() const
{
    return juce::roundToInt(slider.getValue());
}

void ChoiceControl::setSelectedIndex(int index, juce::NotificationType notification)
{
    slider.setValue(index, notification);
    repaint();
}

void ChoiceControl::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds();
    const auto rail = tileRailBounds(bounds);
    const auto caption = tileCaptionBounds(bounds, true);
    const auto enabled = isEnabled();
    const auto pointer = getLocalPoint(nullptr, juce::Desktop::getMousePosition());
    const auto over = enabled && isMouseHovering(*this);
    const auto hovered = hover.amount(over && caption.contains(pointer)) > 0.5f;
    const auto preview = drag.previewIndex();
    const auto clickPreview = items.size() == 2 ? pendingIndex : -1;
    const auto selected = preview >= 0 ? preview : clickPreview >= 0 ? clickPreview : getSelectedIndex();
    const auto moving = drag.isDragging();
    const auto showValue = hovered || drag.keepsValueVisible();
    const auto pressed = pendingIndex >= 0 && !moving;
    const auto marker = tileMarkerBounds(rail, double(selected) / (items.size() - 1));

    paintTileFrame(g, bounds);
    paintTileRail(g, rail, marker, enabled, pressed || moving, over && marker.contains(pointer));
    g.setColour(tileCaptionFill(enabled, pressed, showValue));
    g.fillRect(caption);
    g.setColour(tileCaptionInk(enabled, pressed, showValue));
    if (drawTileCaption(g, showValue || pressed ? items[selected] : title, caption))
        scheduleMarqueeRepaint(*this, marqueePending);
}

void ChoiceControl::mouseDown(const juce::MouseEvent& event)
{
    if (!isEnabled() || !event.mods.isLeftButtonDown() || event.mods.isPopupMenu()) return;

    const auto bounds = getLocalBounds();
    const auto point = event.getPosition();
    if (!tileCaptionBounds(bounds, true).contains(point) && !tileRailBounds(bounds).contains(point)) return;

    const auto direction = event.mods.isShiftDown() ? -1 : 1;
    pendingIndex = (getSelectedIndex() + direction + items.size()) % items.size();
    if (items.size() > 2)
        drag.begin(event, bounds, slider, items.size());
    repaint();
}

void ChoiceControl::mouseDrag(const juce::MouseEvent& event)
{
    if (drag.isActive()) drag.drag(event);
    repaint();
}

void ChoiceControl::mouseUp(const juce::MouseEvent& event)
{
    const auto preview = drag.previewIndex();
    const auto clicked = getLocalBounds().contains(event.getPosition()) && !event.mouseWasDraggedSinceMouseDown();
    const auto selected = preview >= 0 ? preview : clicked ? pendingIndex : -1;
    drag.end(this);
    pendingIndex = -1;
    if (isEnabled() && selected >= 0)
        setSelectedIndex(selected, juce::sendNotificationSync);
    repaint();
}

void ChoiceControl::mouseEnter(const juce::MouseEvent&) { repaint(); }
void ChoiceControl::mouseExit(const juce::MouseEvent&) { repaint(); }
void ChoiceControl::mouseMove(const juce::MouseEvent&) { repaint(); }

void ChoiceControl::enablementChanged()
{
    if (!isEnabled())
    {
        drag.end();
        pendingIndex = -1;
    }
    repaint();
}
}
