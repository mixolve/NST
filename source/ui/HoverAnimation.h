#pragma once

#include "ui/DragCursor.h"

class HoverAnimation final : private juce::Timer
{
public:
    static constexpr int delayMs = 50;
    explicit HoverAnimation(juce::Component& component) : owner(component) {}

    bool isReady(bool hovering)
    {
        if (pointerIsBusy())
        {
            // Ignore temporary cursor positions while a drag hides or restores it.
            if (hovering != requested || isTimerRunning())
            {
                requested = ready;
                waitingForPointer = true;
                if (getTimerInterval() != pointerPollMs)
                    startTimer(pointerPollMs);
            }
            return ready;
        }

        if (waitingForPointer)
        {
            stopTimer();
            waitingForPointer = false;
        }

        if (!hovering)
        {
            stopTimer();
            requested = ready = false;
        }
        else if (!requested)
        {
            requested = true;
            startTimer(delayMs);
        }

        return ready;
    }

private:
    static constexpr int pointerPollMs = 10;

    static bool pointerIsBusy()
    {
        return DragCursor::isManagingPointer()
            || juce::Desktop::getInstance().getNumDraggingMouseSources() > 0;
    }

    void timerCallback() override
    {
        if (pointerIsBusy())
        {
            waitingForPointer = true;
            requested = ready;
            if (getTimerInterval() != pointerPollMs)
                startTimer(pointerPollMs);
            return;
        }

        stopTimer();
        if (!std::exchange(waitingForPointer, false))
            ready = true;
        owner.repaint();
    }

    juce::Component& owner;
    bool requested = false;
    bool ready = false;
    bool waitingForPointer = false;
};
