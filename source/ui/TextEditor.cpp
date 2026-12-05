#include "ui/TextEditor.h"
#include "ui/Style.h"
#include "ui/ClipboardMenu.h"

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
    setColour(juce::TextEditor::highlightedTextColourId, nst::ui::white);
}

void CopyPasteTextEditor::useTileStyle()
{
    using namespace nst::ui;
    setFont(font());
    setJustification(juce::Justification::centred);
    setColour(juce::TextEditor::textColourId, background);
    setColour(juce::CaretComponent::caretColourId, background);
    setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
}

void CopyPasteTextEditor::beginLocalEdit(std::function<void()> onOutsideClickIn)
{
    endLocalEdit();
    auto* scope = findParentComponentOfClass<juce::AudioProcessorEditor>();
    editScope = scope != nullptr ? static_cast<juce::Component*>(scope) : getTopLevelComponent();
    onOutsideClick = std::move(onOutsideClickIn);
    editScope->addMouseListener(&outsideClicks, true);
}

void CopyPasteTextEditor::endLocalEdit()
{
    if (editScope != nullptr) editScope->removeMouseListener(&outsideClicks);
    editScope = nullptr;
    onOutsideClick = nullptr;
    closeContextMenu();
}

void CopyPasteTextEditor::OutsideClickListener::mouseDown(const juce::MouseEvent& event)
{
    auto* target = event.originalComponent;
    const auto* menu = owner.contextMenu.get();
    if (target == nullptr || target == &owner || owner.isParentOf(target)
        || (menu != nullptr && (target == menu || menu->isParentOf(target)))
        || owner.keepsEditOnClick(event))
        return;

    // The callback can remove the editor and this listener.
    const auto dismiss = owner.onOutsideClick;
    if (dismiss) dismiss();
}

bool CopyPasteTextEditor::closeContextMenu()
{
    if (contextMenu == nullptr) return false;

    contextMenu.reset();
    return true;
}

bool CopyPasteTextEditor::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey && closeContextMenu()) return true;
    return juce::TextEditor::keyPressed(key);
}

void CopyPasteTextEditor::paint(juce::Graphics& g)
{
    juce::TextEditor::paint(g);

    const auto selection = getHighlightedRegion();
    if (selection.isEmpty()) return;

    const juce::Graphics::ScopedSaveState saved(g);
    auto clip = getLocalBounds();
    for (auto* child : getChildren())
        if (auto* viewport = dynamic_cast<juce::Viewport*>(child))
        {
            clip = viewport->getBounds();
            break;
        }
    g.reduceClipRegion(clip);
    g.setColour(nst::ui::background);
    for (const auto& area : getTextBounds(selection))
        g.fillRect(area);
}

CopyPasteTextEditor::~CopyPasteTextEditor()
{
    endLocalEdit();
    setLookAndFeel(nullptr);
}

juce::CaretComponent* CopyPasteTextEditor::EditorLookAndFeel::createCaretComponent(juce::Component* owner)
{
    auto* caret = new juce::CaretComponent(owner);
    caret->setColour(juce::CaretComponent::caretColourId,
                    owner != nullptr ? owner->findColour(juce::CaretComponent::caretColourId) : nst::ui::white);
    return caret;
}

void CopyPasteTextEditor::EditorLookAndFeel::drawTextEditorOutline(juce::Graphics& g,int width,int height,juce::TextEditor& editor)
{
    const auto colour = editor.findColour(juce::TextEditor::outlineColourId);
    if (!colour.isTransparent())
        nst::ui::paintFrame(g, {0, 0, width, height}, colour);
}

void CopyPasteTextEditor::mouseDown(const juce::MouseEvent& event)
{
    if(event.mods.isCtrlDown() && !event.mods.isRightButtonDown()) return;
    if (!isPopupMenuEnabled() || !event.mods.isPopupMenu() || getParentComponent() == nullptr)
    {
        juce::TextEditor::mouseDown(event);
        return;
    }
    auto* scope = editScope.getComponent();
    if (scope == nullptr)
        scope = findParentComponentOfClass<juce::AudioProcessorEditor>();
    if (scope == nullptr)
        scope = getTopLevelComponent();

    closeContextMenu();
    const auto selection = getHighlightedRegion();
    const auto anchor = scope->getLocalPoint(this, event.getPosition());
    auto popup = std::make_unique<ClipboardMenu>(anchor, !selection.isEmpty(), !isReadOnly(),
        [editor = juce::Component::SafePointer<CopyPasteTextEditor>(this), selection]
        (std::optional<ClipboardMenu::Action> action)
        {
            if (editor == nullptr)
                return;

            // Pasting can change the editor. Dismiss the menu before running the action.
            editor->closeContextMenu();
            if (action)
            {
                editor->setHighlightedRegion(selection);
                editor->performPopupMenuAction(*action == ClipboardMenu::Action::paste
                    ? juce::StandardApplicationCommandIDs::paste
                    : juce::StandardApplicationCommandIDs::copy);
            }
            if (editor != nullptr && editor->isShowing())
                editor->grabKeyboardFocus();
        });
    popup->setName("text-edit-context-menu");
    scope->addAndMakeVisible(*popup);
    popup->setBounds(scope->getLocalBounds());
    popup->toFront(false);
    contextMenu = std::move(popup);
    if (isCurrentlyModal())
        contextMenu->enterModalState(false, nullptr, false);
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

