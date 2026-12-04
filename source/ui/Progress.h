#pragma once

#include <JuceHeader.h>

namespace nst::ui
{
class RenderProgress final : public juce::Component
{
public:
    RenderProgress();
    void setText(juce::String);
    void paint(juce::Graphics&) override;

private:
    juce::String text { "00" };
};
}
