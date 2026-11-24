#pragma once

#include <JuceHeader.h>

// REAPER reserves transport shortcuts unless its FX keyboard-routing option is enabled.
class ReaperKeyboard final : public juce::VST3ClientExtensions
{
public:
    ReaperKeyboard();
    ~ReaperKeyboard() override;
    void setIHostApplication(Steinberg::FUnknown*) override;
    void setTextEditing(bool);

private:
    struct State;
    std::unique_ptr<State> state;
};
