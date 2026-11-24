#pragma once
#include "Theme.h"
#include "TextEditor.h"

namespace nst::ui
{
class BoxLabel final : public juce::Label
{
public:
    void paint(juce::Graphics&) override;

private:
    bool marqueePending = false;
};

class BoxTextEditor final : public CopyPasteTextEditor
{
public:
    BoxTextEditor();
    void setText(const juce::String&, bool sendTextChangeMessage = true);
    juce::String getText() const;
    void insertTextAtCaret(const juce::String&) override;
    void setHorizontalTextInset(int pixels);
    void cancelEditing() { finishEditing(false); }
    void paintOverChildren(juce::Graphics&) override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void focusGained(FocusChangeType) override;
    void inputAttemptWhenModal() override;
    void enablementChanged() override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    void finishEditing(bool commit);
    void updateHover();
    HoverAnimation hover { *this };
    bool editing = false;
    juce::String rawText;
};

class BoxComboBox final : public juce::ComboBox
{
public:
    BoxComboBox();
    void showPopup() override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    float hoverAmount() { return hover.amount(isEnabled() && isMouseHovering(*this)); }

private:
    void updateHover();
    HoverAnimation hover { *this };
    std::unique_ptr<juce::Component> popup;
};

class PassiveStatusLine final : public juce::Component, private juce::Timer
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

class TablerIconToggleButton final : public juce::ToggleButton
{
public:
    explicit TablerIconToggleButton(const juce::String& iconName);

protected:
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;

private:
    HoverAnimation hover { *this };
    juce::Image iconImage;
};

class ResultDragButton final : public juce::TextButton
{
public:
    ResultDragButton() : juce::TextButton("Drag") {}
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    std::function<void()> onBeginDrag;

private:
    bool dragStarted = false;
};

}
