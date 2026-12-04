#include "Controls.h"
#include "ValueEditor.h"
#include <cmath>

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
    ControlAppearance().paint(g, getLocalBounds());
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

    ControlAppearance().paint(g, bounds);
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

void PassiveStatusLine::setText(const juce::String& text)
{
    const auto next = text.toUpperCase();
    if (displayText == next)
        return;
    displayText = next;
    updateScroll();
    repaint();
}

void PassiveStatusLine::paint(juce::Graphics& g)
{
    g.fillAll(white);
    g.setColour(background);
    g.setFont(font());
    const auto scrolling = drawLoopingText(g, displayText, getLocalBounds().reduced(gap, 0),
                                           font(), juce::Justification::centred);
    if (scrolling) startTimerHz(60);
    else stopTimer();
}
void PassiveStatusLine::resized() { updateScroll(); repaint(); }
int PassiveStatusLine::textWidth() const { return getTextPixelWidth(font(),displayText); }
void PassiveStatusLine::updateScroll() { if(textWidth()>getWidth()-2*gap) startTimerHz(60); else stopTimer(); }
void PassiveStatusLine::timerCallback() { repaint(); }

static void paintInlineAction(juce::Graphics& g, juce::Rectangle<int> bounds,
                              const juce::String& text, bool enabled, bool active, bool highlighted)
{
    if (bounds.getWidth() <= 2 || bounds.getHeight() <= 2)
        return;

    g.setColour(highlighted ? panelBackground : tileCaptionFill(enabled, active, false));
    g.fillRect(bounds);
    g.setColour(highlighted ? white : background);

    const auto zone = bounds.reduced(1).toFloat();
    const auto typeface = font();
    juce::GlyphArrangement reference, glyphs;
    reference.addLineOfText(typeface, "H", 0.0f, 0.0f);
    glyphs.addLineOfText(typeface, text, 0.0f, 0.0f);
    juce::Path cap, ink;
    reference.createPath(cap);
    glyphs.createPath(ink);
    const auto shape = ink.getBounds();
    if (shape.isEmpty() || cap.isEmpty())
        return;

    const auto capBounds = cap.getBounds();
    const auto scale = juce::jmin(zone.getHeight() / capBounds.getHeight(), zone.getWidth() / shape.getWidth());
    g.fillPath(ink, juce::AffineTransform::scale(scale)
        .translated(zone.getCentreX() - shape.getCentreX() * scale,
                    zone.getCentreY() - capBounds.getCentreY() * scale));
}

InlineActionButton::InlineActionButton(const juce::String& text) : juce::TextButton(text)
{
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
}

void InlineActionButton::paintButton(juce::Graphics& g, bool highlighted, bool down)
{
    const auto inverted = hover.amount(isEnabled() && highlighted && !down) > 0.5f;
    paintInlineAction(g, getLocalBounds(), getButtonText(), isEnabled(), down || getToggleState(), inverted);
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
    const auto marker = tileMarkerBounds(rail, getToggleState() != pressed ? 1.0 : 0.0);
    const auto pointer = getLocalPoint(nullptr, juce::Desktop::getMousePosition());
    const auto hovered = hover.amount(enabled && highlighted && caption.contains(pointer)) > 0.5f;
    const auto markerHovered = enabled && highlighted && marker.contains(pointer);

    ControlAppearance().paint(g, bounds);
    paintTileRail(g, rail, marker, enabled, pressed, markerHovered);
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
