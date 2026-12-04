#pragma once
#include <JuceHeader.h>
#include <memory>
#include "ui/Uppercase.h"
class CopyPasteTextEditor : public juce::TextEditor
{
public:
    CopyPasteTextEditor();
    void useTileStyle();
    void beginLocalEdit(std::function<void()> onOutsideClick);
    void endLocalEdit();
    void setText(const juce::String& text, bool sendChangeMessage = true)
    { juce::TextEditor::setText(nst::ui::uppercaseText(text), sendChangeMessage); }
    ~CopyPasteTextEditor() override;
    juce::MouseCursor getMouseCursor() override { return juce::MouseCursor::NormalCursor; }
    void paint(juce::Graphics&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void addPopupMenuItems(juce::PopupMenu&, const juce::MouseEvent*) override;
    void performPopupMenuAction(int menuItemID) override;
protected:
    bool closeContextMenu();
    virtual bool keepsEditOnClick(const juce::MouseEvent&) const { return false; }

private:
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
    std::unique_ptr<juce::Component> contextMenu;
    unsigned int contextMenuGeneration = 0;
};

