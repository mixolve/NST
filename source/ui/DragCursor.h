#pragma once

#include <JuceHeader.h>
#include <optional>

#if JUCE_MAC
namespace drag_cursor_detail
{
void hideSystemCursor();
void showSystemCursor();
}
#endif

class DragCursor final : private juce::Timer
{
public:
    static constexpr int returnTimeoutMs = 40;
    static bool isManagingPointer() noexcept { return activeCursors > 0; }
    ~DragCursor() override { end(); finishReveal(); }
    void hold(const juce::MouseEvent& event)
    {
        auto* peer = event.eventComponent != nullptr ? event.eventComponent->getPeer() : nullptr;
        if (peer == nullptr || peer->getNativeHandle() == nullptr) return;
        if (revealPending) finishReveal();
        if (!source.has_value())
        {
            source = event.source;
            ++activeCursors;
           #if JUCE_MAC
            if (source->isMouse())
            {
                drag_cursor_detail::hideSystemCursor();
                systemCursorHidden = true;
            }
           #endif
            returnPosition = event.getMouseDownScreenPosition().toFloat();
            // Virtual drag coordinates keep values continuous at screen edges and across cursor warps.
            unboundedMovementEnabledByUs = source->canDoUnboundedMovement()
                && !source->isUnboundedMouseMovementEnabled();
            if (unboundedMovementEnabledByUs)
                source->enableUnboundedMouseMovement(true);
            component = event.eventComponent;
            if (component != nullptr)
            {
                original = component->getMouseCursor();
                component->setMouseCursor(juce::MouseCursor::NoCursor);
            }
        }
        source->hideCursor();
        if (!isTimerRunning()) startTimer(50);
    }
    void end()
    {
        if (!source.has_value() || revealPending) return;
        stopTimer();
        if (unboundedMovementEnabledByUs)
            source->enableUnboundedMouseMovement(false);
        unboundedMovementEnabledByUs = false;
        source->setScreenPosition(returnPosition);
        // JUCE can still update the peer cursor during mouseUp.
        source->hideCursor();
        revealPending = true;
        revealDeadline = juce::Time::getMillisecondCounterHiRes() + returnTimeoutMs;
        startTimer(10);
    }
private:
    void finishReveal()
    {
        stopTimer();
        if (!source.has_value()) return;
        revealPending = false;
        if (component != nullptr) component->setMouseCursor(original);
        component = nullptr;
        --activeCursors;
        source->revealCursor();
        source->forceMouseCursorUpdate();
       #if JUCE_MAC
        if (systemCursorHidden)
        {
            drag_cursor_detail::showSystemCursor();
            systemCursorHidden = false;
        }
       #endif
        source.reset();
    }

    void timerCallback() override
    {
        if (revealPending)
        {
            if (!source->getCurrentModifiers().isAnyMouseButtonDown()
                && source->getScreenPosition().getDistanceFrom(returnPosition) > 1.5f
                && juce::Time::getMillisecondCounterHiRes() < revealDeadline)
            {
                source->setScreenPosition(returnPosition);
                return;
            }
            finishReveal();
            return;
        }
        // The OS drag flag can drop while the button is held. Check the actual buttons to recover a missed mouseUp.
        if (!source.has_value() || !source->getCurrentModifiers().isAnyMouseButtonDown()) end();
    }
    inline static int activeCursors = 0;
    std::optional<juce::MouseInputSource> source;
    juce::Component::SafePointer<juce::Component> component;
    juce::MouseCursor original;
    juce::Point<float> returnPosition;
    bool revealPending = false;
    double revealDeadline = 0.0;
   #if JUCE_MAC
    bool systemCursorHidden = false;
   #endif
    bool unboundedMovementEnabledByUs = false;
};
