#pragma once

#include <JuceHeader.h>

namespace nst::ui
{
juce::String formatRenderElapsed(double seconds);

class PassiveStatusLine final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    void setText(const juce::String&);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void updateScroll();

    juce::String displayText;
};
}
