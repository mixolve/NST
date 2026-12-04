#pragma once

#include <JuceHeader.h>
#include "ui/HoverAnimation.h"
#include "ui/RangeDrag.h"

namespace nst::ui
{
class ChoiceControl final : public juce::Component
{
public:
    ChoiceControl(juce::String title, juce::StringArray items);
    int getSelectedIndex() const;
    void setSelectedIndex(int index, juce::NotificationType notification);

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void enablementChanged() override;

    std::function<void()> onChange;

private:
    const juce::String title;
    const juce::StringArray items;
    juce::Slider slider;
    RangeIndicator drag;
    HoverAnimation hover { *this };
    int pendingIndex = -1;
    bool marqueePending = false;
};
}
