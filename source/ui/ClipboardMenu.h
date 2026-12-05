#pragma once

#include <JuceHeader.h>
#include <optional>

#include "ui/DisclosureAnimation.h"
#include "ui/HoverAnimation.h"

class ClipboardMenu final : public juce::Component
{
public:
    enum class Action { copy, paste };
    using Completion = std::function<void(std::optional<Action>)>;

    ClipboardMenu(juce::Point<int> anchor, bool canCopy, bool canPaste, Completion);

    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void inputAttemptWhenModal() override { close(); }

private:
    class Panel final : public juce::Component
    {
        void paint(juce::Graphics&) override;
    };

    class ActionButton final : public juce::TextButton
    {
    public:
        ActionButton(const char* label, bool enabled);

    private:
        void paintButton(juce::Graphics&, bool over, bool down) override;
        HoverAnimation hover { *this };
    };

    void close(std::optional<Action> action = {});
    void completeClose();

    const juce::Point<int> anchor;
    Completion onComplete;
    Panel panel;
    juce::Component content;
    juce::Viewport viewport;
    ActionButton copyButton, pasteButton;
    DisclosureAnimation reveal;
    std::optional<Action> selectedAction;
    bool opened = false;
    bool closing = false;
};
