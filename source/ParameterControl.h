#pragma once

#include "Controls.h"
#include "NumericValueBox.h"

#include <functional>
#include <optional>

namespace nst::ui
{
class ParameterControl final : public juce::Component
{
public:
    ParameterControl(const juce::String& name, juce::Slider& slider,
                     std::optional<double> resetValue, const juce::String& caption = {});

    ~ParameterControl() override;
    void resized() override;
    void refresh();
    void enablementChanged() override;
    void setBottomControl(juce::Component&);
    void setRandomAction(std::function<void()>);
    void setRandomActionEnabled(bool);

private:
    class Caption final : public juce::TextButton
    {
    public:
        explicit Caption(NumericValueBox&);
        void paintButton(juce::Graphics&, bool, bool) override;

    private:
        NumericValueBox& value;
        HoverAnimation hover;
        bool marqueePending = false;
    };

    juce::Slider& slider;
    NumericValueBox value;
    Caption title { value };
    juce::Component::SafePointer<juce::Component> bottomControl;
    std::unique_ptr<InlineActionButton> randomAction;
};

}
