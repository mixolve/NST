#pragma once

#include <JuceHeader.h>
#include "ui/HoverAnimation.h"

namespace nst::ui
{
class InlineActionButton final : public juce::TextButton
{
public:
    explicit InlineActionButton(const juce::String& text, bool keepSelectionVisible = false);
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;

private:
    const bool keepSelectionVisible;
    HoverAnimation hover { *this };
};

class RailButton : public juce::TextButton
{
public:
    enum class Mode { momentary, toggle };
    explicit RailButton(const juce::String& text, Mode mode = Mode::momentary);
    void reserveBottomStrip() { hasBottomStrip = true; repaint(); }
    void setBottomControl(juce::Component&);
    bool hitTest(int x, int y) override;
    void resized() override;

protected:
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;
    void mouseMove(const juce::MouseEvent&) override;

private:
    juce::Component::SafePointer<juce::Component> bottomControl;
    HoverAnimation hover { *this };
    bool hasBottomStrip = false;
    bool marqueePending = false;
};

class ActionTile final : public juce::Component
{
public:
    ActionTile(const juce::String& title, const juce::String& bottomTitle);
    void resized() override;

    RailButton primary;
    InlineActionButton secondary;
};
}
