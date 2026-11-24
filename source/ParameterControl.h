#pragma once

#include "Theme.h"
#include "NumericValueBox.h"

#include <functional>

namespace nst::ui
{
class ParameterControl final : public juce::Component
{
public:
    ParameterControl(const juce::String& name, juce::Slider& slider,
                     double resetValue,
                     int titleTrailingInset = 0);

    void resized() override;
    void refresh();
    void enablementChanged() override;


private:
    class ResetTitleButton final : public juce::TextButton, private juce::Timer
    {
    public:
        ResetTitleButton();
        ~ResetTitleButton() override;
        void paintButton(juce::Graphics&, bool, bool) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseExit(const juce::MouseEvent&) override;
        bool keyPressed(const juce::KeyPress&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        void enablementChanged() override;
        std::function<void()> onReset;

    private:
        void timerCallback() override;
        void restoreTitle();

        juce::String originalTitle;
        class DismissListener;
        std::unique_ptr<DismissListener> dismissListener;
        juce::Image resetIcon;
        HoverAnimation hover { *this };
        bool confirmationFlash=false;
        bool marqueePending=false;
        bool promptActive = false, pointerDown = false, gestureCancelled = false;
        bool consumeInitialRelease = false, confirming = false;
    };

    juce::Slider& slider;
    const int titleTrailingInset;
    const double resetValue;
    ResetTitleButton title;
    NumericValueBox value;
};

}
