#pragma once

#include <JuceHeader.h>
#include "ui/HoverAnimation.h"
#include "ui/ClipboardMenu.h"
#include "ui/TextEditor.h"

namespace nst::ui
{
class TextParameter final : public juce::Component, private juce::Timer
{
public:
    explicit TextParameter(juce::String title);
    void setText(const juce::String&, bool notify = false);
    const juce::String& getText() const noexcept { return text; }
    void cancelEditing();
    bool isEditing() const noexcept { return editor != nullptr; }

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void enablementChanged() override;

    std::function<void()> onTextChange;

private:
    void showEditor();
    void finishEditing(bool commit);
    void timerCallback() override;

    const juce::String title;
    juce::String text;
    HoverAnimation hover { *this };
    ClipboardMenu clipboard;
    std::unique_ptr<CopyPasteTextEditor> editor;
    bool pressed = false;
    bool resetReady = false;
    bool marqueePending = false;
};
}
