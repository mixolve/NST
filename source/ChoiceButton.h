#pragma once
#include "Theme.h"

class ChoiceButton final : public juce::TextButton {
public:
 explicit ChoiceButton(const juce::String& text) : juce::TextButton(text) { setWantsKeyboardFocus(false); setMouseClickGrabsKeyboardFocus(false); }
 void paintButton(juce::Graphics& g, bool over, bool down) override {
     ControlAppearance style(isEnabled() && getToggleState(),hover.amount(isEnabled() && (over || down)));
     style.normalFrameVisible=false;style.paint(g,getLocalBounds());
     g.setColour(isEnabled()?style.contentColour():nst::ui::light);
     g.setFont(nst::ui::font());g.drawFittedText(nst::ui::uppercaseText(getButtonText()),getLocalBounds().reduced(nst::ui::gap,0),juce::Justification::centred,1,0.75f);
 }
private: HoverAnimation hover{*this};

};
