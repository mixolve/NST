#pragma once

#include <JuceHeader.h>
#include "ui/HoverAnimation.h"

namespace nst::ui
{
class ResultDragField final : public juce::Component
{
public:
    ResultDragField();
    void paint(juce::Graphics&) override;
    void enablementChanged() override;
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

    std::function<void()> onBeginDrag;

private:
    HoverAnimation hover { *this };
    bool armed = false;
};
}
