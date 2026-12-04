#pragma once
#include <JuceHeader.h>
#include "ui/DisclosureAnimation.h"
#include <functional>
#include <memory>
#include <vector>

class ClipboardMenu final : public juce::Component
{
public:
    ClipboardMenu(juce::Rectangle<int> anchorBounds, bool canCopy, bool canPaste,
                  std::function<void(int)> onSelect, std::function<void()> onClose);

    void paintOverChildren(juce::Graphics& graphics) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;
    void inputAttemptWhenModal() override { close(); }
    bool keyPressed(const juce::KeyPress& key) override { if (key == juce::KeyPress::escapeKey) { close(); return true; } return false; }

private:
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    float scrollRemainder = 0.0f;
    void choose(int index);
    void close();
    void updateReveal();
    void completeClose();

    juce::Component revealClip, choiceContent;
    class RowViewport final : public juce::Viewport
    {
    public:
        std::function<void(const juce::MouseEvent&, const juce::MouseWheelDetails&)> onWheel;
        void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        { if (onWheel) onWheel(e, w); }
    } choiceViewport;
    DisclosureAnimation reveal;
    int pendingChoice = -1;
    bool animationStarted = false, closePosted = false;
    juce::Rectangle<int> anchorBounds;
    std::vector<std::unique_ptr<juce::TextButton>> choiceButtons;
    juce::Rectangle<int> panelBounds;
    std::function<void(int)> onSelect;
    std::function<void()> onClose;
    bool closing = false;
};

