#pragma once

#include "DragCursor.h"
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
        const auto rail = nst::ui::tileRailBounds(bounds);
        const auto size = rail.getHeight();
        if (rail.getWidth() < size || slider.getMaximum() <= slider.getMinimum()) return {};
        return nst::ui::tileMarkerBounds(rail, rangePosition(slider));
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

    bool begin(const juce::MouseEvent& event, juce::Rectangle<int> bounds, juce::Slider& slider,
               int choices = 0)
    {
        const auto point = event.getPosition();
        const auto rail = nst::ui::tileRailBounds(bounds);
        if (!event.mods.isLeftButtonDown() || event.mods.isPopupMenu()
            || (!rail.contains(point) && !nst::ui::tileCaptionBounds(bounds, true).contains(point)))
            return false;

        target = &slider;
        revealUntil = 0.0;
        position = rangePosition(slider);
        choiceCount = choices;
        lastDistance = 0.0;
        travel = juce::jmax(1, rail.getWidth() - rail.getHeight());
        return true;
    }

    bool isActive() const { return target != nullptr; }
    bool isDragging() const { return gesture != nullptr; }
    bool keepsValueVisible() const
    {
        return isDragging() || juce::Time::getMillisecondCounterHiRes() < revealUntil;
    }

    int previewIndex() const
    {
        if (choiceCount < 2 || !isDragging()) return -1;
        const auto index = juce::roundToInt(position * (choiceCount - 1));
        return choiceCount == 2 ? juce::jlimit(0, 1, index)
                                : (index % choiceCount + choiceCount) % choiceCount;
    }

    void drag(const juce::MouseEvent& event)
    {
        if (!target) return;

        const auto offset = event.position - event.mouseDownPosition;
        if (!isDragging())
        {
            if (event.getDistanceFromDragStart() < 4) return;
            vertical = std::abs(offset.y) > std::abs(offset.x);
            cursor.hold(event, true, true);
            cursor.setReturnPosition(event.getMouseDownScreenPosition().toFloat());
            gesture = std::make_unique<juce::Slider::ScopedDragNotification>(*target);
        }

        const auto distance = double(vertical ? -offset.y : offset.x);
        const auto scale = event.mods.isShiftDown() ? 0.1 : 1.0;
        const auto next = position + (distance - lastDistance) * scale / (4.0 * travel);
        lastDistance = distance;
        if (choiceCount > 2)
        {
            const auto period = double(choiceCount) / (choiceCount - 1);
            position = std::fmod(next, period);
            if (position < 0.0) position += period;
        }
        else
        {
            position = juce::jlimit(0.0, 1.0, next);
        }

        if (choiceCount == 0)
            target->setValue(valueAt(*target, position), juce::sendNotificationSync);
    }

    void end(juce::Component* releasedControl = nullptr)
    {
        revealUntil = 0.0;
        if (releasedControl != nullptr && isDragging())
        {
            // Keep the value visible while the cursor returns to its drag origin.
            constexpr int revealDelayMs = 50;
            revealUntil = juce::Time::getMillisecondCounterHiRes() + revealDelayMs;
            juce::Timer::callAfterDelay(revealDelayMs + 1,
                [safe = juce::Component::SafePointer<juce::Component>(releasedControl)]
                {
                    if (safe != nullptr) safe->repaint();
                });
        }
        cursor.end();
        gesture.reset();
        target = nullptr;
    }

private:
    juce::Component::SafePointer<juce::Slider> target;
    std::unique_ptr<juce::Slider::ScopedDragNotification> gesture;
    DragCursor cursor;
    double position = 0.0;
    double lastDistance = 0.0;
    double revealUntil = 0.0;
    int travel = 1;
    int choiceCount = 0;
    bool vertical = false;
};

class ValueEditor final : public CopyPasteTextEditor, private juce::Slider::Listener
{
public:
    ValueEditor() { juce::Desktop::getInstance().addGlobalMouseListener(&external); }
    ~ValueEditor() override
    {
        juce::Desktop::getInstance().removeGlobalMouseListener(&external);
        if (target != nullptr) target->removeListener(this);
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
            setText(formatText ? formatText() : target->getTextFromValue(target->getValue()), false);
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
    std::function<double(const juce::String&)> parseText;
    std::function<juce::String()> formatText;
    juce::Component::SafePointer<juce::Component> indicatorAnchor;
    RangeIndicator indicator;
    double remainder = 0.0, lastWheelValue = 0.0;
};
