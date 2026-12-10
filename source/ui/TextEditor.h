#pragma once
#include <JuceHeader.h>
#include <memory>
#include "ui/Uppercase.h"
class ClipboardMenu;

class CopyPasteTextEditor : public juce::TextEditor
{
public:
    CopyPasteTextEditor();
    void useTileStyle();
    void beginLocalEdit(std::function<void()> onOutsideClick, ClipboardMenu* footer = nullptr);
    void endLocalEdit();
    bool hasClipboardFooter() const { return clipboardControls != nullptr; }
    std::function<void()> onClipboardVisibilityChanged;
    void setText(const juce::String& text, bool sendChangeMessage = true)
    { juce::TextEditor::setText(nst::ui::uppercaseText(text), sendChangeMessage); }
    ~CopyPasteTextEditor() override;
    juce::MouseCursor getMouseCursor() override { return juce::MouseCursor::NormalCursor; }
    void paint(juce::Graphics&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void mouseDown(const juce::MouseEvent& event) override;
protected:
    virtual bool keepsEditOnClick(const juce::MouseEvent&) const { return false; }

private:
    bool hideOwnedClipboard();
    void toggleOwnedClipboard();

    class OutsideClickListener final : public juce::MouseListener
    {
    public:
        explicit OutsideClickListener(CopyPasteTextEditor& ownerIn) : owner(ownerIn) {}
        void mouseDown(const juce::MouseEvent&) override;

    private:
        CopyPasteTextEditor& owner;
    };

    class EditorLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        juce::CaretComponent* createCaretComponent(juce::Component* owner) override;
        void drawTextEditorOutline(juce::Graphics&,int,int,juce::TextEditor&) override;
    } editorLookAndFeel;
    juce::Component::SafePointer<juce::Component> editScope;
    OutsideClickListener outsideClicks { *this };
    std::function<void()> onOutsideClick;
    std::unique_ptr<ClipboardMenu> ownedClipboard;
    ClipboardMenu* clipboardControls = nullptr;
};

