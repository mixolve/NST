#pragma once
#include <JuceHeader.h>
#include "ControlAppearance.h"
#include <memory>
#include "UppercaseText.h"
class CopyPasteTextEditor : public juce::TextEditor
{
public:
    CopyPasteTextEditor();
    void paint(juce::Graphics& g) override;
    void setText(const juce::String& text, bool sendChangeMessage = true)
    { juce::TextEditor::setText(nst::ui::uppercaseText(text), sendChangeMessage); }
    ~CopyPasteTextEditor() override;
    juce::MouseCursor getMouseCursor() override { return juce::MouseCursor::NormalCursor; }
    void mouseDown(const juce::MouseEvent& event) override;
    void addPopupMenuItems(juce::PopupMenu&, const juce::MouseEvent*) override;
    void performPopupMenuAction(int menuItemID) override;
private:
    class EditorLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        juce::CaretComponent* createCaretComponent(juce::Component* owner) override;
        void drawTextEditorOutline(juce::Graphics&,int,int,juce::TextEditor&) override;
    } editorLookAndFeel;
    std::unique_ptr<juce::Component> contextMenu;
};

class ExplicitCommitTextEditor final : public CopyPasteTextEditor
{
public:
    ExplicitCommitTextEditor();
    void inputAttemptWhenModal() override { grabKeyboardFocus(); }
};

