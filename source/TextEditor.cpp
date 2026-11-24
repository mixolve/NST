#include "TextEditor.h"
#include "Theme.h"
#include "ChoicePopup.h"

namespace
{
class UppercaseEditorInputFilter final : public juce::TextEditor::InputFilter {
public: juce::String filterNewText(juce::TextEditor&, const juce::String& text) override
{ return nst::ui::uppercaseText(text); }
};
}

CopyPasteTextEditor::CopyPasteTextEditor()
{
    setInputFilter(new UppercaseEditorInputFilter(), true);
    setLookAndFeel(&editorLookAndFeel);
    setMouseCursor(juce::MouseCursor::NormalCursor);
    setIndents(2, 0);
    setBorder(juce::BorderSize<int>(1));
    setColour(juce::CaretComponent::caretColourId, nst::ui::white);
    setColour(juce::TextEditor::highlightColourId, juce::Colours::transparentBlack);
    setColour(juce::TextEditor::highlightedTextColourId, nst::ui::black);
}

void CopyPasteTextEditor::paint(juce::Graphics& g)
{
    juce::TextEditor::paint(g);
    const auto selection=getHighlightedRegion();
    if(selection.isEmpty()) return;
    g.setColour(nst::ui::light.withMultipliedAlpha(hasKeyboardFocus(true)?1.0f:0.5f));
    g.reduceClipRegion(getLocalBounds().reduced(1));
    for(const auto& bounds:getTextBounds(selection))
        g.fillRect(bounds.reduced(0,juce::jmin(2,bounds.getHeight()/2)).withTrimmedTop(1));
}

CopyPasteTextEditor::~CopyPasteTextEditor()
{
    contextMenu.reset();
    setLookAndFeel(nullptr);
}

juce::CaretComponent* CopyPasteTextEditor::EditorLookAndFeel::createCaretComponent(juce::Component* owner)
{
    auto* caret = new juce::CaretComponent(owner);
    caret->setColour(juce::CaretComponent::caretColourId, nst::ui::white);
    return caret;
}

void CopyPasteTextEditor::EditorLookAndFeel::drawTextEditorOutline(juce::Graphics& g,int width,int height,juce::TextEditor& editor)
{
    const auto focused=editor.hasKeyboardFocus(true) && !editor.isReadOnly();
    const auto colour=editor.findColour(focused?juce::TextEditor::focusedOutlineColourId:juce::TextEditor::outlineColourId);
    ControlAppearance style(false,0.0f,focused && !colour.isTransparent());
    style.normalFrameVisible=!colour.isTransparent();style.normalBorder=colour;
    style.paintFrame(g,juce::Rectangle<int>(0,0,width,height));
}

void CopyPasteTextEditor::mouseDown(const juce::MouseEvent& event)
{
    if(event.mods.isCtrlDown() && !event.mods.isRightButtonDown()) return;
    if (!isPopupMenuEnabled() || !event.mods.isPopupMenu() || getParentComponent() == nullptr)
    {
        juce::TextEditor::mouseDown(event);
        return;
    }
    auto* scope = getTopLevelComponent();
    contextMenu.reset();
    const auto selection = getHighlightedRegion();
    auto anchor = juce::Rectangle<int>(std::max(96, getWidth()), nst::ui::controlHeight);
    anchor.setCentre(scope->getLocalPoint(this, event.getPosition()));
    auto popup = std::make_unique<ChoicePopup>(anchor, juce::StringArray { "COPY", "PASTE" },
        std::vector<bool> { !selection.isEmpty(), !isReadOnly() }, -1,
        [safeThis = juce::Component::SafePointer<CopyPasteTextEditor>(this), selection](int choice)
        {
            if (safeThis == nullptr) return;
            safeThis->setHighlightedRegion(selection);
            safeThis->performPopupMenuAction(choice == 0 ? juce::StandardApplicationCommandIDs::copy
                                                        : juce::StandardApplicationCommandIDs::paste);
            if (safeThis->isShowing()) safeThis->grabKeyboardFocus();
        },
        [safeThis = juce::Component::SafePointer<CopyPasteTextEditor>(this)]
        {
            if (safeThis == nullptr) return;
            safeThis->contextMenu.reset();
            if (safeThis->isShowing()) safeThis->grabKeyboardFocus();
        });
    popup->setName("text-edit-context-menu");
    scope->addAndMakeVisible(*popup);
    popup->setBounds(scope->getLocalBounds());
    popup->toFront(false);
    auto* menu = popup.get();
    contextMenu = std::move(popup);
    // Keep the menu above its modal text editor so its actions remain clickable.
    menu->enterModalState(false, nullptr, false);
}

void CopyPasteTextEditor::addPopupMenuItems(juce::PopupMenu& menu, const juce::MouseEvent*)
{
    menu.addItem(juce::StandardApplicationCommandIDs::copy, "COPY", !getHighlightedRegion().isEmpty());
    menu.addItem(juce::StandardApplicationCommandIDs::paste, "PASTE", !isReadOnly());
}

void CopyPasteTextEditor::performPopupMenuAction(int id)
{
    if (id == juce::StandardApplicationCommandIDs::copy) copyToClipboard();
    else if (id == juce::StandardApplicationCommandIDs::paste) pasteFromClipboard();
}

ExplicitCommitTextEditor::ExplicitCommitTextEditor()
{
    setColour(juce::CaretComponent::caretColourId, nst::ui::white);
}

