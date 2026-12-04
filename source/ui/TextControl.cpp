#include "ui/TextControl.h"
#include "ui/Style.h"

namespace nst::ui
{
TextParameter::TextParameter(juce::String titleIn)
    : title(std::move(titleIn))
{
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
}

void TextParameter::setText(const juce::String& next, bool notify)
{
    const auto canonical = uppercaseText(next);
    if (canonical == text) return;

    text = canonical;
    repaint();
    if (notify && onTextChange) onTextChange();
}

void TextParameter::paint(juce::Graphics& g)
{
    const auto enabled = isEnabled();
    const auto editing = isEditing();
    const auto hovered = hover.amount(enabled && isMouseHovering(*this)) > 0.5f;
    const auto held = enabled && pressed && !resetReady;
    const auto caption = tileCaptionBounds(getLocalBounds());
    paintTileFrame(g, getLocalBounds());
    g.setColour(tileCaptionFill(enabled, editing || held, hovered || resetReady));
    g.fillRect(caption);
    if (editing) return;

    g.setColour(tileCaptionInk(enabled, held, hovered || resetReady));
    if (resetReady)
    {
        drawTileCaption(g, "RESET?", caption);
        return;
    }

    if (hovered || held)
    {
        const auto type = font();
        const auto display = text.isEmpty() ? juce::String::charToString(0x2014) : text;
        g.setFont(type);
        if (drawLoopingText(g, display, caption.reduced(tileInnerGap, 0), type))
            scheduleMarqueeRepaint(*this, marqueePending);
    }
    else if (drawTileCaption(g, title, caption))
    {
        scheduleMarqueeRepaint(*this, marqueePending);
    }
}

void TextParameter::resized()
{
    if (editor != nullptr) editor->setBounds(tileCaptionBounds(getLocalBounds()));
}

void TextParameter::mouseEnter(const juce::MouseEvent&) { repaint(); }
void TextParameter::mouseExit(const juce::MouseEvent&) { repaint(); }

void TextParameter::mouseDown(const juce::MouseEvent& event)
{
    if (!isEnabled() || isEditing() || !event.mods.isLeftButtonDown() || event.mods.isPopupMenu()) return;

    pressed = true;
    if (tileCaptionBounds(getLocalBounds()).contains(event.getPosition()) && !event.mods.isAnyModifierKeyDown())
        startTimer(500);
    repaint();
}

void TextParameter::mouseDrag(const juce::MouseEvent& event)
{
    if (resetReady || event.getDistanceFromDragStart() < 4) return;

    stopTimer();
    pressed = resetReady = false;
    repaint();
}

void TextParameter::mouseUp(const juce::MouseEvent& event)
{
    stopTimer();
    const auto wasPressed = std::exchange(pressed, false);
    const auto reset = std::exchange(resetReady, false);
    repaint();
    if (!wasPressed || !isEnabled()) return;

    if (reset)
    {
        if (tileCaptionBounds(getLocalBounds()).contains(event.getPosition())) setText({}, true);
    }
    else if (getLocalBounds().contains(event.getPosition()) && !event.mouseWasDraggedSinceMouseDown())
        showEditor();
}

void TextParameter::enablementChanged()
{
    if (!isEnabled())
    {
        stopTimer();
        pressed = resetReady = false;
        cancelEditing();
    }
    repaint();
}

void TextParameter::timerCallback()
{
    stopTimer();
    resetReady = pressed;
    repaint();
}

void TextParameter::showEditor()
{
    editor = std::make_unique<CopyPasteTextEditor>();
    editor->useTileStyle();
    editor->setText(text, false);
    editor->onReturnKey = [this] { finishEditing(true); };
    editor->onEscapeKey = [this] { finishEditing(false); };
    addAndMakeVisible(*editor);
    resized();
    editor->beginLocalEdit([this] { cancelEditing(); });
    if (editor->isShowing()) editor->grabKeyboardFocus();
    editor->selectAll();
    repaint();
}

void TextParameter::cancelEditing()
{
    finishEditing(false);
}

void TextParameter::finishEditing(bool commit)
{
    if (editor == nullptr) return;

    auto closing = std::move(editor);
    const auto entered = closing->getText();
    closing->endLocalEdit();
    closing->setVisible(false);
    hover.inherit(isEnabled() && isMouseHovering(*this));
    repaint();
    if (commit) setText(entered, true);
}
}
