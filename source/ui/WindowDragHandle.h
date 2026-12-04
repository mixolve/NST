#pragma once

#include "ui/WindowGeometry.h"

class WindowDragHandle final : public juce::Component
{
public:
    explicit WindowDragHandle(juce::Component& component)
        : owner(&component)
    {
        setName("window-drag-handle");
        setWantsKeyboardFocus(false);
        setMouseClickGrabsKeyboardFocus(false);
    }

    ~WindowDragHandle() override { finishDrag(); }


    void mouseDown(const juce::MouseEvent& event) override
    {
        finishDrag();
        if (owner != nullptr && owner->isShowing()) owner->grabKeyboardFocus();
        armed = owner != nullptr && event.mods.isLeftButtonDown()
            && !event.mods.isAnyModifierKeyDown() && window_geometry::canMoveNativeWindow(*owner);
        if (!armed) return;

        const auto bounds = window_geometry::getBounds(*owner);
        startWindowPosition = bounds.getPosition();
        draggedWindowSize = { bounds.getWidth(), bounds.getHeight() };
        snapTargets = window_geometry::getSnapTargets(*owner);
        startPointerPosition = juce::Desktop::getMousePosition();
    }

    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (!armed) return;
        if (owner == nullptr || !event.mods.isLeftButtonDown())
        {
            finishDrag();
            return;
        }
        if (!dragging)
        {
            if (event.getDistanceFromDragStart() < 4) return;

            dragging = true;
            setMouseCursor(juce::MouseCursor::NoCursor);
            cursorHidden = getPeer() != nullptr && event.source.isDragging();
            if (cursorHidden) window_geometry::setWindowDragActive(*owner, true);
        }

        window_geometry::setPosition(*owner, dragPosition(juce::Desktop::getMousePosition()));
        if (cursorHidden) window_geometry::hideWindowDragCursor();
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (dragging && owner != nullptr)
            window_geometry::setPosition(*owner, dragPosition(juce::Desktop::getMousePosition()));
        finishDrag();
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (cursorHidden) window_geometry::hideWindowDragCursor();
    }

    void visibilityChanged() override
    {
        if (!isShowing()) finishDrag();
    }

private:
    void finishDrag()
    {
        armed = false;
        if (!dragging) return;
        dragging = false;
        setMouseCursor(juce::MouseCursor::NormalCursor);
        if (cursorHidden)
            window_geometry::setWindowDragActive(owner != nullptr ? *owner.getComponent()
                : static_cast<juce::Component&>(*this), false);
        cursorHidden = false;
    }

    juce::Point<int> dragPosition(const juce::Point<int> pointerPosition) const
    {
        const auto raw = startWindowPosition + pointerPosition - startPointerPosition;
        const auto snapped = window_geometry::snapPosition(
            { raw.x, raw.y, draggedWindowSize.x, draggedWindowSize.y }, snapTargets);
        return { snapped.x, snapped.y };
    }

    juce::Component::SafePointer<juce::Component> owner;
    juce::Point<int> startWindowPosition, startPointerPosition, draggedWindowSize;
    std::vector<window_geometry::SnapTarget> snapTargets;
    bool armed = false, dragging = false, cursorHidden = false;
};
