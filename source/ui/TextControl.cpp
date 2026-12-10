#include "ui/TextControl.h"
#include "ui/Style.h"

namespace nst::ui
{
TextParameter::TextParameter(juce::String titleIn)
    : title(std::move(titleIn))
{
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
    clipboard.onPasteWithoutEditor = [this](const juce::String& value) { setText(value, true); };
    clipboard.setEditor(nullptr);
    addAndMakeVisible(clipboard);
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
    const auto hovered = hover.isReady(enabled && isMouseHovering(*this));
    const auto held = enabled && pressed && !resetReady;
    const auto caption = tileCaptionBounds(getLocalBounds(), false, true);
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
        const auto display = text.isEmpty() ? juce::String::charToString(0x2014) : text;
        // Use both caption lines for prompt previews instead of a single line.
        // Normalize embedded line breaks so later lines are not lost in the preview.
        const auto preview = display.replace("\r", " ").replace("\n", " ");
        if (drawTileCaption(g, preview, caption, true))
            scheduleMarqueeRepaint(*this, marqueePending);
    }
    else if (drawTileCaption(g, title, caption))
    {
        scheduleMarqueeRepaint(*this, marqueePending);
    }
}

void TextParameter::resized()
{
    clipboard.setBounds(tileBottomActionBounds(getLocalBounds()));
    if (editor != nullptr) editor->setBounds(tileCaptionBounds(getLocalBounds(), false, true).reduced(gap, 2));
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
    editor->setMultiLine(true, true);
    editor->setScrollbarsShown(false);
    editor->setReturnKeyStartsNewLine(false);
    editor->setIndents(0, 0);
    editor->setBorder(juce::BorderSize<int>());
    editor->setText(text, false);
    editor->onReturnKey = [this] { finishEditing(true); };
    editor->onEscapeKey = [this] { finishEditing(false); };
    addAndMakeVisible(*editor);
    resized();
    editor->beginLocalEdit([this] { cancelEditing(); }, &clipboard);
    if (editor->isShowing()) editor->grabKeyboardFocus();
    editor->setCaretPosition(editor->getTotalNumChars());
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
    repaint();
    if (commit) setText(entered, true);
}
}
