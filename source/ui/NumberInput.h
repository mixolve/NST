#pragma once
#include "ui/NumberEditor.h"

class NumericValueBox final : public juce::Component, private juce::Slider::Listener
{
public:
    explicit NumericValueBox(juce::Slider& slider) : target(slider)
    {
        setWantsKeyboardFocus(false);
        setMouseClickGrabsKeyboardFocus(false);
        target.addListener(this);
    }
    ~NumericValueBox() override
    {
        target.removeListener(this);
        hideEditor(true);
    }
    void setHasBottomAction() { hasBottomAction = true; resized(); repaint(); }
    bool isDragging() const { return direct.isDragging(); }
    bool keepsValueVisible() const { return direct.keepsValueVisible(); }
    void cancelDrag()
    {
        direct.end();
        updateAppearance();
    }
    void paint(juce::Graphics& g) override
    {
        using namespace nst::ui;
        const auto bounds = getLocalBounds();
        const auto editing = editor != nullptr;
        paintTileFrame(g, bounds);
        const auto enabled = isEnabled();
        const auto rail = tileRailBounds(bounds);
        const auto marker = RangeIndicator::markerBounds(bounds, target);
        const auto cursor = getLocalPoint(nullptr, juce::Desktop::getMousePosition());
        const auto interacting = direct.isActive();
        const auto markerHovered = enabled && marker.contains(cursor);
        const auto hasReset = bool(onReset);
        // Reset hover changes the interior only. The marker fill is the border.
        paintTileRail(g, rail, marker, enabled);

        const auto hovered = resetHover.isReady(hasReset && markerHovered && !interacting);
        if (hasReset)
        {
            if (resetPressed || hovered)
            {
                g.setColour(resetPressed ? white : panelBackground);
                g.fillRect(marker.reduced(lineWidth));
            }
            g.setColour(hovered && !resetPressed ? white : background);
            drawInlineActionText(g, marker.reduced(0, lineWidth), "R");
        }

        if (editing)
        {
            g.setColour(tileCaptionFill(enabled, true, false));
            g.fillRect(readoutBounds());
        }
    }

    juce::String getDisplayText() const { return target.getTextFromValue(target.getValue()); }

    void resized() override
    {
        if (editor)
            editor->setBounds(readoutBounds());
    }
    void enablementChanged() override
    {
        if (!isEnabled())
        {
            pressed = resetPressed = false;
            cancelDrag();
            hideEditor(true);
        }
        updateAppearance();
    }
    void mouseEnter(const juce::MouseEvent&) override { updateAppearance(); }
    void mouseMove(const juce::MouseEvent&) override { updateAppearance(); }
    void mouseExit(const juce::MouseEvent&) override { updateAppearance(); }

    void mouseDown(const juce::MouseEvent& event) override
    {
        if (isResetPress(event))
        {
            resetPressed = true;
            updateAppearance();
            return;
        }
        if (!canAdjust() || !readoutBounds().contains(event.getPosition())
            || !direct.begin(event, getLocalBounds(), target))
            return;

        pressed = true;
        updateAppearance();
    }

    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (resetPressed && event.getDistanceFromDragStart() >= 4)
        {
            resetPressed = false;
            updateAppearance();
        }
        if (!direct.isActive()) return;
        direct.drag(event);
        updateAppearance();
    }

    void mouseUp(const juce::MouseEvent& event) override
    {
        if (std::exchange(resetPressed, false))
        {
            if (isEnabled() && onReset && !event.mods.isAnyModifierKeyDown()
                && !event.mouseWasDraggedSinceMouseDown()
                && RangeIndicator::markerBounds(getLocalBounds(), target).contains(event.getPosition()))
            {
                onReset();
                if (editor != nullptr)
                {
                    editor->setText(getDisplayText(), false);
                    editor->setCaretPosition(editor->getTotalNumChars());
                }
            }
            updateAppearance();
            return;
        }

        const auto clicked = std::exchange(pressed, false) && getLocalBounds().contains(event.getPosition())
            && !isDragging() && !event.mouseWasDraggedSinceMouseDown();
        direct.end(this);
        updateAppearance();
        if (clicked) showEditor();
    }

    bool isPressed() const { return pressed; }

    void mouseWheelMove(const juce::MouseEvent& event,const juce::MouseWheelDetails& wheel) override
    {
        const auto local=event.getEventRelativeTo(this);
        const auto increment = RangeIndicator::wheelIncrement(getLocalBounds(), event.mods, wheel);
        if (!canAdjust() || target.getInterval() >= 1.0 || direct.isActive() || resetPressed || increment == 0.0
            || !readoutBounds().contains(local.getPosition()))
        {
            if (event.originalComponent == this)
                juce::Component::mouseWheelMove(event, wheel);
            return;
        }

        if (!juce::approximatelyEqual(lastWheelValue, target.getValue()))
            wheelRemainder = 0.0;
        const auto desired = juce::jlimit(0.0, 1.0,
            RangeIndicator::rangePosition(target) + wheelRemainder + increment);
        const auto next = target.getNormalisableRange().snapToLegalValue(RangeIndicator::valueAt(target, desired));
        if (!juce::approximatelyEqual(next, target.getValue()))
        {
            juce::Slider::ScopedDragNotification gesture(target);
            target.setValue(next, juce::sendNotificationSync);
        }
        lastWheelValue = target.getValue();
        wheelRemainder = desired - RangeIndicator::rangePosition(target);
    }
    bool isBeingEdited() const { return editor!=nullptr; }
    void showEditor()
    {
        if(!isEnabled() || editor) return;
        cancelDrag();
        editor=std::make_unique<ValueEditor>();
        editor->setIndicatorAnchor(this);
        editor->onClipboardVisibilityChanged = [this] { resized(); repaint(); };
        editor->useTileStyle();
        editor->setText(target.getTextFromValue(target.getValue()),false);
        editor->onReturnKey = [this]
        {
            if (editor->getText().trim().isNotEmpty()) hideEditor(false);
        };
        editor->onEscapeKey=[this] { hideEditor(true); };
        addAndMakeVisible(*editor);
        resized();
        if (onEditorVisibilityChanged) onEditorVisibilityChanged(true);
        editor->beginLocalEdit([this] { hideEditor(true); });
        if (editor->isShowing()) editor->grabKeyboardFocus();
        editor->selectAll();
        sliderValueChanged(&target);
    }
    void hideEditor(bool discard)
    {
        if(!editor) return;
        auto closing=std::move(editor);
        const auto text=closing->getText();
        closing->endLocalEdit();
        closing->setVisible(false);
        if (!discard && text.trim().isNotEmpty() && text != target.getTextFromValue(target.getValue()))
        {
            const auto entered = target.getValueFromText(text);
            if (std::isfinite(entered))
                target.setValue(juce::jlimit(target.getMinimum(), target.getMaximum(), entered),
                                juce::sendNotificationSync);
        }
        if(onEditorVisibilityChanged) onEditorVisibilityChanged(false);
        sliderValueChanged(&target);
    }
    std::function<void()> onReset;
    std::function<void(bool)> onEditorVisibilityChanged;
    std::function<void()> onAppearanceChanged;
private:
    juce::Rectangle<int> readoutBounds() const
    {
        return nst::ui::tileCaptionBounds(getLocalBounds(), true, hasBottomAction || (editor != nullptr && editor->hasClipboardFooter()));
    }

    bool canAdjust() const
    {
        return isEnabled() && !editor && isVisible()
            && !isCurrentlyBlockedByAnotherModalComponent();
    }

    void sliderValueChanged(juce::Slider*) override { updateAppearance(); }

    void updateAppearance()
    {
        repaint();
        if (onAppearanceChanged) onAppearanceChanged();
    }

    bool isResetPress(const juce::MouseEvent& event)
    {
        return isEnabled() && !isCurrentlyBlockedByAnotherModalComponent() && onReset
            && event.mods.isLeftButtonDown() && !event.mods.isPopupMenu()
            && !event.mods.isAnyModifierKeyDown()
            && RangeIndicator::markerBounds(getLocalBounds(), target).contains(event.getPosition());
    }

    juce::Slider& target;
    RangeIndicator direct;
    HoverAnimation resetHover { *this };
    std::unique_ptr<ValueEditor> editor;
    bool hasBottomAction = false;
    double wheelRemainder=0.0,lastWheelValue=0.0;
    bool pressed = false, resetPressed = false;
};
