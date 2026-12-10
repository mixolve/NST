#pragma once

#include "ui/Buttons.h"

class ClipboardMenu final : public juce::Component, private juce::Timer
{
public:
    ClipboardMenu();
    void setEditor(juce::TextEditor*);
    std::function<void(const juce::String&)> onPasteWithoutEditor;
    void resized() override;
    void paint(juce::Graphics&) override;
    std::function<bool(const juce::String&)> acceptsClipboardText;

private:
    void timerCallback() override;
    bool canPaste(const juce::String&) const;
    juce::Component::SafePointer<juce::TextEditor> editor;
    nst::ui::InlineActionButton copyButton { "CP" }, pasteButton { "PST" };
};
