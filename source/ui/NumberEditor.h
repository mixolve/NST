#pragma once

#include "ui/RangeDrag.h"
#include "ui/TextEditor.h"

class ValueEditor final : public CopyPasteTextEditor, private juce::Slider::Listener
{
public:
    ValueEditor() { juce::Desktop::getInstance().addGlobalMouseListener(&external); }
    ~ValueEditor() override
    {
        juce::Desktop::getInstance().removeGlobalMouseListener(&external);
        if (target != nullptr) target->removeListener(this);
    }

    void setTarget(juce::Slider& slider)
    {
        if (target != nullptr) target->removeListener(this);
        target = &slider;
        target->addListener(this);
    }

    void setIndicatorAnchor(juce::Component* anchor) { indicatorAnchor=anchor; }
    bool beginIndicatorDrag(const juce::MouseEvent& event)
    {
        const auto bounds=indicatorAnchor!=nullptr
            ? getLocalArea(indicatorAnchor,indicatorAnchor->getLocalBounds()) : getLocalBounds();
        if (target == nullptr || !nst::ui::tileRailBounds(bounds).contains(event.getPosition())
            || !indicator.begin(event, bounds, *target)) return false;
        return true;
    }
    bool isIndicatorDragging() const { return indicator.isActive(); }

    void mouseDown(const juce::MouseEvent& event) override
    {
        if (!beginIndicatorDrag(event))
            CopyPasteTextEditor::mouseDown(event);
    }
    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (!indicator.isActive()) { CopyPasteTextEditor::mouseDrag(event); return; }
        juce::Component::SafePointer<ValueEditor> safeThis(this);
        indicator.drag(event);
        if (safeThis != nullptr && event.mouseWasDraggedSinceMouseDown())
        {
            setText(target->getTextFromValue(target->getValue()), false);
            selectAll();
        }
    }
    void mouseUp(const juce::MouseEvent& event) override
    {
        if (indicator.isActive()) { indicator.end(); return; }
        CopyPasteTextEditor::mouseUp(event);
    }

    void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override
    {
        if (target == nullptr)
        {
            CopyPasteTextEditor::mouseWheelMove(event, wheel);
            return;
        }
        if (wheel.isInertial || target->getMaximum() <= target->getMinimum()) return;
        auto delta = std::abs(wheel.deltaY) >= std::abs(wheel.deltaX) ? wheel.deltaY : -wheel.deltaX;
        if (std::abs(delta) < 1.0e-6f) return;
        if (wheel.isReversed) delta = -delta;

        juce::Component::SafePointer<ValueEditor> safeThis(this);
        juce::Slider::ScopedDragNotification gesture(*target);
        const auto enteredText = getText().trim();
        if (!enteredText.isEmpty())
        {
            const auto value = target->getValueFromText(enteredText);
            if (std::isfinite(value))
                target->setValue(juce::jlimit(target->getMinimum(), target->getMaximum(), value),
                                 juce::sendNotificationSync);
            if (safeThis == nullptr) return;
        }
        RangeIndicator::applyWheel(*target, event, wheel, remainder, lastWheelValue);
        if (safeThis == nullptr) return;
        setText(target->getTextFromValue(target->getValue()), false);
        selectAll();
    }

private:
    bool keepsEditOnClick(const juce::MouseEvent& event) const override
    {
        auto* anchor = indicatorAnchor.getComponent();
        return target != nullptr && anchor != nullptr && event.originalComponent == anchor
            && nst::ui::tileRailBounds(anchor->getLocalBounds()).contains(
                event.getEventRelativeTo(anchor).getPosition());
    }

    class ExternalListener final : public juce::MouseListener
    {
    public:
        explicit ExternalListener(ValueEditor& editor) : owner(editor) {}
        void mouseDown(const juce::MouseEvent& event) override
        {
            if (owner.keepsEditOnClick(event))
                owner.beginIndicatorDrag(event.getEventRelativeTo(&owner));
        }
        void mouseDrag(const juce::MouseEvent& event) override
        {
            if (owner.isIndicatorDragging() && event.originalComponent == owner.indicatorAnchor.getComponent())
                owner.mouseDrag(event.getEventRelativeTo(&owner));
        }
        void mouseUp(const juce::MouseEvent& event) override
        {
            if (owner.isIndicatorDragging() && event.originalComponent == owner.indicatorAnchor.getComponent())
                owner.mouseUp(event.getEventRelativeTo(&owner));
        }
    private:
        ValueEditor& owner;
    } external { *this };
    void sliderValueChanged(juce::Slider*) override
    {
        if (auto* parent = getParentComponent()) parent->repaint(getBounds().expanded(0, 4));
        else repaint();
    }

    juce::Component::SafePointer<juce::Slider> target;
    juce::Component::SafePointer<juce::Component> indicatorAnchor;
    RangeIndicator indicator;
    double remainder = 0.0, lastWheelValue = 0.0;
};
