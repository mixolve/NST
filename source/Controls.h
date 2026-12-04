#pragma once
#include "Theme.h"
#include "ValueEditor.h"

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
    std::unique_ptr<CopyPasteTextEditor> editor;
    bool pressed = false;
    bool resetReady = false;
    bool marqueePending = false;
};

class ChoiceControl final : public juce::Component
{
public:
    ChoiceControl(juce::String title, juce::StringArray items);
    int getSelectedIndex() const;
    void setSelectedIndex(int index, juce::NotificationType notification);

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void enablementChanged() override;

    std::function<void()> onChange;

private:
    const juce::String title;
    const juce::StringArray items;
    juce::Slider slider;
    RangeIndicator drag;
    HoverAnimation hover { *this };
    int pendingIndex = -1;
    bool marqueePending = false;
};

class PassiveStatusLine final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    void setText(const juce::String&);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void updateScroll();
    int textWidth() const;

    juce::String displayText;
};

class InlineActionButton final : public juce::TextButton
{
public:
    explicit InlineActionButton(const juce::String& text);
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;

private:
    HoverAnimation hover { *this };
};

class RailButton : public juce::TextButton
{
public:
    enum class Mode { momentary, toggle };
    explicit RailButton(const juce::String& text, Mode mode = Mode::momentary);
    void reserveBottomStrip() { hasBottomStrip = true; repaint(); }
    void setBottomControl(juce::Component&);
    void resized() override;

protected:
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;
    void mouseMove(const juce::MouseEvent&) override;

private:
    juce::Component::SafePointer<juce::Component> bottomControl;
    HoverAnimation hover { *this };
    bool hasBottomStrip = false;
    bool marqueePending = false;
};

class ActionTile final : public juce::Component
{
public:
    ActionTile(const juce::String& title, const juce::String& bottomTitle);
    void resized() override;

    RailButton primary;
    InlineActionButton secondary;
};

class ResultDragField final : public juce::Component
{
public:
    ResultDragField();
    void paint(juce::Graphics&) override;
    void enablementChanged() override;
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

    std::function<void()> onBeginDrag;

private:
    HoverAnimation hover { *this };
    bool armed = false;
};

}
