#pragma once

#include "ui/DragCursor.h"
#include "ui/Style.h"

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
            cursor.hold(event);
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
