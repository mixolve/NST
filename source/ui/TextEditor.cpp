#include "ui/TextEditor.h"
#include "ui/Style.h"
#include "ui/ClipboardMenu.h"
#include "ui/NumberControl.h"
#include <cmath>

namespace
{
class UppercaseEditorInputFilter final : public juce::TextEditor::InputFilter {
public: juce::String filterNewText(juce::TextEditor&, const juce::String& text) override
{ return nst::ui::uppercaseText(text); }
};
}

CopyPasteTextEditor::CopyPasteTextEditor()
{
    setPopupMenuEnabled(false);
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

void CopyPasteTextEditor::beginLocalEdit(std::function<void()> onOutsideClickIn, ClipboardMenu* footer)
{
    endLocalEdit();
    auto* scope = findParentComponentOfClass<juce::AudioProcessorEditor>();
    editScope = scope != nullptr ? static_cast<juce::Component*>(scope) : getTopLevelComponent();
    onOutsideClick = std::move(onOutsideClickIn);
    editScope->addMouseListener(&outsideClicks, true);

    clipboardControls = footer;
    if (footer != nullptr)
        footer->setEditor(this);
}

bool CopyPasteTextEditor::hideOwnedClipboard()
{
    if (ownedClipboard == nullptr)
        return false;

    clipboardControls = nullptr;
    ownedClipboard.reset();
    if (onClipboardVisibilityChanged)
        onClipboardVisibilityChanged();
    return true;
}

void CopyPasteTextEditor::toggleOwnedClipboard()
{
    if (hideOwnedClipboard() || clipboardControls != nullptr)
        return;

    auto* footerOwner = static_cast<juce::Component*>(findParentComponentOfClass<nst::ui::ParameterControl>());
    if (footerOwner == nullptr)
        footerOwner = getParentComponent();
    if (footerOwner != nullptr)
    {
        ownedClipboard = std::make_unique<ClipboardMenu>();
        ownedClipboard->acceptsClipboardText = [](const juce::String& text)
        {
            const auto normalized = text.trim().replaceCharacter(',', '.');
            auto cursor = normalized.getCharPointer();
            const auto first = cursor;
            const auto value = juce::CharacterFunctions::readDoubleValue(cursor);
            return cursor != first && cursor.isEmpty() && std::isfinite(value);
        };
        clipboardControls = ownedClipboard.get();
        clipboardControls->setEditor(this);
        clipboardControls->setBounds(nst::ui::tileBottomActionBounds(footerOwner->getLocalBounds()));
        footerOwner->addAndMakeVisible(*clipboardControls);
        if (onClipboardVisibilityChanged)
            onClipboardVisibilityChanged();
    }
}

void CopyPasteTextEditor::endLocalEdit()
{
    if (editScope != nullptr) editScope->removeMouseListener(&outsideClicks);
    editScope = nullptr;
    onOutsideClick = nullptr;
    if (clipboardControls != nullptr)
        clipboardControls->setEditor(nullptr);
    clipboardControls = nullptr;
    ownedClipboard.reset();
}

void CopyPasteTextEditor::OutsideClickListener::mouseDown(const juce::MouseEvent& event)
{
    auto* target = event.originalComponent;
    const auto* menu = owner.clipboardControls;
    if (target == nullptr || target == &owner || owner.isParentOf(target)
        || (menu != nullptr && (target == menu || menu->isParentOf(target)))
        || owner.keepsEditOnClick(event))
        return;

    // The callback can remove the editor and this listener.
    const auto dismiss = owner.onOutsideClick;
    if (dismiss) dismiss();
}

bool CopyPasteTextEditor::keyPressed(const juce::KeyPress& key)
{
    if (key.isKeyCode(juce::KeyPress::escapeKey) && hideOwnedClipboard())
        return true;
    if (isMultiLine() && !isReadOnly() && key.isKeyCode(juce::KeyPress::returnKey)
        && key.getModifiers().isShiftDown())
    {
        insertTextAtCaret("\n");
        return true;
    }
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
    if (event.mods.isPopupMenu())
    {
        toggleOwnedClipboard();
        return;
    }
    if (!event.mods.isCtrlDown())
    {
        hideOwnedClipboard();
        juce::TextEditor::mouseDown(event);
    }
}
