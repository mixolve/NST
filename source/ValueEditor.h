#pragma once

#include "TextEditor.h"
#include "Theme.h"

class RangeIndicator
{
public:
    static constexpr double stepsForFullRange = 20.0;
    static double move(double position, double steps, const juce::ModifierKeys& mods)
    {
        const auto step = (mods.isShiftDown() ? 0.1 : 1.0) / stepsForFullRange;
        return juce::jlimit(0.0, 1.0, position + steps * step);
    }
    static double rangePosition(juce::Slider& slider)
    {
        const auto range = slider.getNormalisableRange();
        if (range.end <= range.start) return 0.0;
        const auto value = juce::jlimit(range.start, range.end, slider.getValue());
        if (range.start > 0.0 && range.skew < 1.0 && !range.symmetricSkew)
            return juce::jlimit(0.0, 1.0, std::log(value / range.start) / std::log(range.end / range.start));
        return juce::jlimit(0.0, 1.0, slider.valueToProportionOfLength(value));
    }

    static void paint(juce::Graphics& g, juce::Rectangle<int> bounds,
                                    juce::Slider& slider, juce::Colour colour)
    {
        if (bounds.getWidth() < 4 || slider.getMaximum() <= slider.getMinimum()) return;
        const auto x = bounds.getX() + juce::roundToInt((bounds.getWidth() - 4) * rangePosition(slider));
        g.setColour(colour);
        g.fillRect(x, bounds.getY() - 4, 4, 8);
    }


    static double valueAt(juce::Slider& slider, double position)
    {
        position = juce::jlimit(0.0, 1.0, position);
        const auto range = slider.getNormalisableRange();
        if (range.start > 0.0 && range.skew < 1.0 && !range.symmetricSkew)
        {
            if (position <= 0.0) return range.start;
            if (position >= 1.0) return range.end;
            return range.start * std::exp(position * std::log(range.end / range.start));
        }
        return slider.proportionOfLengthToValue(position);
    }

    static juce::Rectangle<int> markerBounds(juce::Rectangle<int> bounds, juce::Slider& slider)
    {
        if (bounds.getWidth() < 4 || slider.getMaximum() <= slider.getMinimum()) return {};
        const auto x=bounds.getX()+juce::roundToInt((bounds.getWidth()-4)*rangePosition(slider));
        return { x,bounds.getY()-4,4,8 };
    }
    static bool contains(const juce::MouseEvent& event,juce::Rectangle<int> bounds,juce::Slider& slider)
    { return markerBounds(bounds,slider).contains(event.getPosition()); }

    static void applyWheel(juce::Slider& slider, const juce::MouseEvent& event,
                           const juce::MouseWheelDetails& wheel, double& remainder, double& lastValue)
    {
        auto delta = std::abs(wheel.deltaY) >= std::abs(wheel.deltaX) ? wheel.deltaY : -wheel.deltaX;
        if (wheel.isInertial || std::abs(delta) < 1.0e-6f || slider.getMaximum() <= slider.getMinimum()) return;
        if (wheel.isReversed) delta = -delta;
        if (!juce::approximatelyEqual(lastValue, slider.getValue())) remainder = 0.0;
        const auto movement = wheel.isSmooth ? double(delta) : (delta > 0.0f ? 1.0 : -1.0);
        const auto desired = move(rangePosition(slider) + remainder, movement, event.mods);
        slider.setValue(valueAt(slider, desired), juce::sendNotificationSync);
        // Accumulate changes smaller than a legal step for discrete parameters.
        remainder = desired - rangePosition(slider);
        lastValue = slider.getValue();
    }

    bool begin(const juce::MouseEvent& event, juce::Rectangle<int> bounds, juce::Slider& slider)
    {
        if (!event.mods.isLeftButtonDown() || !contains(event, bounds, slider)) return false;
        target = &slider;
        position = rangePosition(slider);
        lastX = event.getScreenX();
        travel = juce::jmax(1, bounds.getWidth() - 4);
        return true;
    }

    bool isActive() const { return target != nullptr; }
    void drag(const juce::MouseEvent& event)
    {
        if (target == nullptr || !event.mouseWasDraggedSinceMouseDown()) return;
        if (gesture == nullptr) gesture = std::make_unique<juce::Slider::ScopedDragNotification>(*target);
        const auto steps = double(event.getScreenX() - lastX) * stepsForFullRange / travel;
        position = move(position, steps, event.mods);
        lastX = event.getScreenX();
        target->setValue(valueAt(*target, position), juce::sendNotificationSync);
    }
    void end() { gesture.reset(); target = nullptr; }

private:
    juce::Component::SafePointer<juce::Slider> target;
    std::unique_ptr<juce::Slider::ScopedDragNotification> gesture;
    double position = 0.0;
    int lastX = 0, travel = 1;
};

inline bool isEmptyValueBackground(const juce::Component* component)
{
    return component != nullptr && (component == component->getTopLevelComponent()
        || typeid(*component) == typeid(juce::Component)
        || dynamic_cast<const juce::Viewport*>(component) != nullptr
        || bool(component->getProperties()["emptyEditorBackground"]));
}

class ValueEditor final : public CopyPasteTextEditor, private juce::Slider::Listener
{
public:
    ValueEditor() { juce::Desktop::getInstance().addGlobalMouseListener(&external); }
    ~ValueEditor() override
    {
        juce::Desktop::getInstance().removeGlobalMouseListener(&external);
        if (target != nullptr) target->removeListener(this);
    }

    void paintIndicator(juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        if (target != nullptr) RangeIndicator::paint(g, bounds, *target, nst::ui::white);
    }

    void setNumericControl(juce::Slider* control,
                           std::function<double(const juce::String&)> parser = {},
                           std::function<juce::String()> formatter = {})
    {
        if (target != nullptr) target->removeListener(this);
        target = control;
        if (target != nullptr) target->addListener(this);
        parseText = std::move(parser);
        formatText = std::move(formatter);
    }

    void setIndicatorAnchor(juce::Component* anchor) { indicatorAnchor=anchor; }
    bool beginIndicatorDrag(const juce::MouseEvent& event)
    {
        const auto bounds=indicatorAnchor!=nullptr
            ? getLocalArea(indicatorAnchor,indicatorAnchor->getLocalBounds()) : getLocalBounds();
        if (target == nullptr || !indicator.begin(event,bounds,*target)) return false;
        dragTarget=event.originalComponent;
        return true;
    }
    bool isIndicatorDragging() const { return indicator.isActive(); }

    std::function<void()> onBackgroundClick;
    bool canModalEventBeSentToComponent(const juce::Component* component) override
    {
        if (isEmptyValueBackground(component)) return true;
        if (indicator.isActive() && component==dragTarget.getComponent()) return true;
        if (target==nullptr) return false;
        const auto bounds=indicatorAnchor!=nullptr
            ? getLocalArea(indicatorAnchor,indicatorAnchor->getLocalBounds()) : getLocalBounds();
        return RangeIndicator::markerBounds(bounds,*target).contains(
            getLocalPoint(nullptr,juce::Desktop::getMousePosition()));
    }
    void inputAttemptWhenModal() override
    {
        auto* root=getTopLevelComponent();
        auto* clicked=root->getComponentAt(root->getLocalPoint(nullptr,juce::Desktop::getMousePosition()));
        if (isEmptyValueBackground(clicked) && onBackgroundClick) { onBackgroundClick(); return; }
        grabKeyboardFocus();
    }
    void mouseDown(const juce::MouseEvent& event) override
    {
        if (beginIndicatorDrag(event)) return;
        if (event.originalComponent != this && !isParentOf(event.originalComponent))
        {
            if (event.mods.isLeftButtonDown() && isEmptyValueBackground(event.originalComponent) && onBackgroundClick)
                onBackgroundClick();
            return;
        }
        CopyPasteTextEditor::mouseDown(event);
    }
    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (!indicator.isActive()) { CopyPasteTextEditor::mouseDrag(event); return; }
        juce::Component::SafePointer<ValueEditor> safeThis(this);
        indicator.drag(event);
        if (safeThis != nullptr && event.mouseWasDraggedSinceMouseDown())
        {
            setText(formatText ? formatText() : target->getTextFromValue(target->getValue()), false);
            selectAll();
        }
    }
    void mouseUp(const juce::MouseEvent& event) override
    {
        if (indicator.isActive()) { indicator.end(); dragTarget=nullptr; return; }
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
            const auto value = parseText ? parseText(enteredText) : target->getValueFromText(enteredText);
            target->setValue(juce::jlimit(target->getMinimum(), target->getMaximum(), value),
                             juce::sendNotificationSync);
            if (safeThis == nullptr) return;
        }
        RangeIndicator::applyWheel(*target, event, wheel, remainder, lastWheelValue);
        if (safeThis == nullptr) return;
        setText(formatText ? formatText() : target->getTextFromValue(target->getValue()), false);
        selectAll();
    }

private:
    class ExternalListener final : public juce::MouseListener
    {
    public:
        explicit ExternalListener(ValueEditor& editor) : owner(editor) {}
        bool accepts(const juce::MouseEvent& e) const
        {
            return owner.isShowing() && e.originalComponent != nullptr && e.originalComponent != &owner
                && !owner.isParentOf(e.originalComponent)
                && e.originalComponent->getTopLevelComponent() == owner.getTopLevelComponent();
        }
        void mouseDown(const juce::MouseEvent& e) override
        { if (accepts(e)) owner.mouseDown(e.getEventRelativeTo(&owner)); }
        void mouseDrag(const juce::MouseEvent& e) override
        { if (accepts(e) && owner.isIndicatorDragging()) owner.mouseDrag(e.getEventRelativeTo(&owner)); }
        void mouseUp(const juce::MouseEvent& e) override
        { if (accepts(e) && owner.isIndicatorDragging()) owner.mouseUp(e.getEventRelativeTo(&owner)); }
    private:
        ValueEditor& owner;
    } external { *this };
    void sliderValueChanged(juce::Slider*) override
    {
        if (auto* parent = getParentComponent()) parent->repaint(getBounds().expanded(0, 4));
        else repaint();
    }

    juce::Component::SafePointer<juce::Slider> target;
    std::function<double(const juce::String&)> parseText;
    std::function<juce::String()> formatText;
    juce::Component::SafePointer<juce::Component> indicatorAnchor;
    juce::Component::SafePointer<juce::Component> dragTarget;
    RangeIndicator indicator;
    double remainder = 0.0, lastWheelValue = 0.0;
};
