#pragma once
#include "ValueEditor.h"

class NumericValueBox final : public juce::Component, private juce::Slider::Listener, private juce::Timer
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
    void setNumericControlEnabled(bool enabled) { numeric=enabled; repaint(); }
    void setHasBottomAction() { hasBottomAction = true; resized(); repaint(); }
    void setInteractionEnabled(bool enabled)
    {
        interactive = enabled;
        if (!enabled)
        {
            stopTimer();
            pressed = resetReady = false;
            cancelDrag();
            hideEditor(true);
        }
        repaint();
    }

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
        ControlAppearance().paint(g, bounds);
        if (numeric)
        {
            const auto rail = tileRailBounds(bounds);
            const auto marker = RangeIndicator::markerBounds(bounds, target);
            const auto cursor = getLocalPoint(nullptr, juce::Desktop::getMousePosition());
            const auto interacting = direct.isActive() || (editor != nullptr && editor->isIndicatorDragging());
            paintTileRail(g, rail, marker, interactive, interacting,
                          interactive && marker.contains(cursor));
        }

        if (editing)
        {
            g.setColour(tileCaptionFill(interactive, true, false));
            g.fillRect(readoutBounds());
        }
    }

    juce::String getDisplayText() const { return target.getTextFromValue(target.getValue()); }

    void resized() override
    {
        if (editor)
            editor->setBounds(readoutBounds());
    }
    void enablementChanged() override { setInteractionEnabled(isEnabled()); }
    void mouseEnter(const juce::MouseEvent&) override { updateAppearance(); }
    void mouseMove(const juce::MouseEvent&) override { updateAppearance(); }
    void mouseExit(const juce::MouseEvent&) override { updateAppearance(); }

    void mouseDown(const juce::MouseEvent& event) override
    {
        if (hasBottomAction && !readoutBounds().contains(event.getPosition())
            && !nst::ui::tileRailBounds(getLocalBounds()).contains(event.getPosition()))
            return;
        if (!canAdjust() || !direct.begin(event, getLocalBounds(), target)) return;

        pressed = true;
        resetReady = false;
        if (onReset && readoutBounds().contains(event.getPosition()) && !event.mods.isAnyModifierKeyDown())
            startTimer(500);
        updateAppearance();
    }

    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (resetReady || !direct.isActive()) return;

        if (event.getDistanceFromDragStart() >= 4) stopTimer();
        direct.drag(event);
        updateAppearance();
    }

    void mouseUp(const juce::MouseEvent& event) override
    {
        stopTimer();
        const auto clicked = pressed && getLocalBounds().contains(event.getPosition())
            && !isDragging() && !event.mouseWasDraggedSinceMouseDown();
        const auto confirmedReset = resetReady;
        pressed = resetReady = false;
        direct.end(this);
        updateAppearance();

        if (confirmedReset)
        {
            // JUCE also sets its drag flag for a stationary long press.
            if (onReset && canAdjust() && readoutBounds().contains(event.getPosition()))
                onReset();
            return;
        }

        if (clicked) showEditor();
    }

    bool isPressed() const { return pressed; }
    bool isResetReady() const { return resetReady; }

    void mouseWheelMove(const juce::MouseEvent& event,const juce::MouseWheelDetails& wheel) override
    {
        const auto local=event.getEventRelativeTo(this);
        if(canAdjust() && event.mods.isCtrlDown() && (getLocalBounds().contains(local.getPosition())
            || RangeIndicator::contains(local,getLocalBounds(),target)))
        {
            juce::Slider::ScopedDragNotification gesture(target);
            RangeIndicator::applyWheel(target,event,wheel,wheelRemainder,lastWheelValue);
            return;
        }
        if(event.originalComponent == this) juce::Component::mouseWheelMove(event,wheel);
    }
    bool isBeingEdited() const { return editor!=nullptr; }
    void showEditor()
    {
        if(!interactive || editor) return;
        cancelDrag();
        hover.inherit(false);
        editor=std::make_unique<ValueEditor>();
        editor->setIndicatorAnchor(this);
        if(numeric) editor->setNumericControl(&target);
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
        hover.inherit(interactive && nst::ui::isMouseHovering(*this));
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
        return nst::ui::tileCaptionBounds(getLocalBounds(), numeric, hasBottomAction);
    }

    bool canAdjust() const
    {
        return interactive && numeric && !editor && isVisible()
            && !isCurrentlyBlockedByAnotherModalComponent();
    }

    void sliderValueChanged(juce::Slider*) override { updateAppearance(); }

    void updateAppearance()
    {
        repaint();
        if (onAppearanceChanged) onAppearanceChanged();
    }

    void timerCallback() override
    {
        stopTimer();
        if (!pressed || !isEnabled() || isDragging()) return;

        resetReady = true;
        cancelDrag();
    }

    juce::Slider& target;
    RangeIndicator direct;
    std::unique_ptr<ValueEditor> editor;
    HoverAnimation hover { *this };
    bool hasBottomAction = false;
    double wheelRemainder=0.0,lastWheelValue=0.0;
    bool numeric=true,interactive=true,pressed=false,resetReady=false;
};
