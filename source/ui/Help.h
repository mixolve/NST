#pragma once

#include "ui/Style.h"

namespace nst::ui
{
class ControlHelp final : private juce::Timer
{
public:
    explicit ControlHelp(juce::Component& ownerIn) : owner(ownerIn) { startTimerHz(60); }

    void setBounds(juce::Rectangle<int> area) { bounds = area; }

    static void describe(juce::Component& component, const juce::String& description)
    {
        component.getProperties().set("controlHelp", description);
    }

    static void setScope(juce::Component& component)
    {
        component.getProperties().set("controlHelpScope", true);
    }

    static juce::String textAt(juce::Component& component, juce::Point<int> position)
    {
        if (!component.isVisible() || !component.getLocalBounds().contains(position)) return {};

        // Use the actual cells, so disabled and passive controls can still be described.
        for (int i = component.getNumChildComponents(); --i >= 0;)
            if (auto* child = component.getChildComponent(i))
                if (auto text = textAt(*child, child->getLocalPoint(&component, position)); text.isNotEmpty())
                    return text;

        return component.getProperties()["controlHelp"].toString();
    }

    void paint(juce::Graphics& graphics)
    {
        if (text.isEmpty() || bounds.isEmpty()) return;

        const juce::Graphics::ScopedSaveState state(graphics);
        graphics.reduceClipRegion(bounds);
        graphics.setColour(background);
        graphics.fillRect(bounds);
        graphics.setColour(white);
        const auto elapsed = juce::Time::getMillisecondCounterHiRes() - startedAtMs;
        const auto helpFont = font();
        graphics.setFont(helpFont);
        scrolling = drawLoopingText(graphics, text, bounds.reduced(gap, 0), helpFont,
                                     juce::Justification::centredLeft, juce::jmax(0.0, elapsed - 800.0) * 0.002);
    }

    void updateFromPointer(juce::Component* hit, juce::Point<int> screen, juce::ModifierKeys mods, bool dragging)
    {
        if (!mods.isCtrlDown() || !mods.isShiftDown() || hit == nullptr
            || (hit != &owner && !owner.isParentOf(hit)))
        {
            setText({});
            return;
        }

        if (!mods.isAnyMouseButtonDown() && !dragging)
        {
            auto* scope = &owner;
            for (auto* component = hit; component != &owner; component = component->getParentComponent())
                if (static_cast<bool>(component->getProperties()["controlHelpScope"]))
                {
                    scope = component;
                    break;
                }
            setText(uppercaseText(textAt(*scope, scope->getLocalPoint(nullptr, screen))));
        }
    }

private:
    void timerCallback() override
    {
        const auto* peer = owner.getTopLevelComponent()->getPeer();
        if (!owner.isShowing() || (peer != nullptr ? !peer->isFocused() : !owner.hasKeyboardFocus(true)))
        {
            setText({});
            return;
        }

        const auto mods = juce::ModifierKeys::getCurrentModifiersRealtime();
        if (!mods.isCtrlDown() || !mods.isShiftDown())
        {
            setText({});
            return;
        }

        auto& desktop = juce::Desktop::getInstance();
        const auto mouse = desktop.getMainMouseSource();
        const auto screen = mouse.getScreenPosition().roundToInt();
        updateFromPointer(desktop.findComponentAt(screen), screen, mods, mouse.isDragging());
        if (scrolling && juce::Time::getMillisecondCounterHiRes() - startedAtMs >= 800.0)
            owner.repaint(bounds);
    }

    void setText(const juce::String& next)
    {
        if (text == next) return;
        text = next;
        scrolling = false;
        startedAtMs = juce::Time::getMillisecondCounterHiRes();
        owner.repaint(bounds);
    }

    juce::Component& owner;
    juce::Rectangle<int> bounds;
    juce::String text;
    double startedAtMs = 0.0;
    bool scrolling = false;
};
}
