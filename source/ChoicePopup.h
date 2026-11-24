#pragma once
#include "ChoiceButton.h"
#include "DisclosureAnimation.h"
#include <functional>
#include <memory>
#include <vector>

class ChoicePopup final : public juce::Component
{
public:
    ChoicePopup(juce::Rectangle<int> anchorBounds,
                    juce::StringArray choices,
                    std::vector<bool> enabledChoices,
                    int selectedIndex,
                    std::function<void(int)> onSelect,
                    std::function<void()> onClose);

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
    int selectedIndex = -1;
    int pendingChoice = -1;
    bool animationStarted = false, closePosted = false;
    juce::Rectangle<int> anchorBounds;
    juce::StringArray choices;
    std::vector<std::unique_ptr<ChoiceButton>> choiceButtons;
    juce::Rectangle<int> panelBounds;
    std::function<void(int)> onSelect;
    std::function<void()> onClose;
    bool closing = false;
};

