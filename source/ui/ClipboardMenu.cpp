#include "ui/ClipboardMenu.h"
#include "ui/Help.h"
#include "ui/Style.h"

ClipboardMenu::ClipboardMenu()
{
    setOpaque(true);
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
    const auto configure = [this](auto& button, bool paste)
    {
        button.onClick = [this, paste]
        {
            const auto target = editor;
            if (paste)
            {
                const auto text = juce::SystemClipboard::getTextFromClipboard();
                if (!canPaste(text))
                    return;
                if (target != nullptr && !target->isReadOnly())
                    target->insertTextAtCaret(text);
                else if (target == nullptr && onPasteWithoutEditor)
                    onPasteWithoutEditor(text);
            }
            else if (target != nullptr && !target->getHighlightedRegion().isEmpty())
                target->copyToClipboard();

            if (target != nullptr && target->isShowing())
                target->grabKeyboardFocus();
        };
        addAndMakeVisible(button);
    };
    configure(copyButton, false);
    configure(pasteButton, true);
    nst::ui::ControlHelp::describe(copyButton, "CP. COPIES THE SELECTED TEXT.");
    nst::ui::ControlHelp::describe(pasteButton, "PST. INSERTS CLIPBOARD TEXT.");
    timerCallback();
    startTimerHz(12);
}

void ClipboardMenu::setEditor(juce::TextEditor* target)
{
    editor = target;
    timerCallback();
}

void ClipboardMenu::timerCallback()
{
    copyButton.setEnabled(editor != nullptr && !editor->getHighlightedRegion().isEmpty());
    pasteButton.setEnabled(canPaste(juce::SystemClipboard::getTextFromClipboard()));
}

bool ClipboardMenu::canPaste(const juce::String& text) const
{
    const auto writable = editor != nullptr ? !editor->isReadOnly() : bool(onPasteWithoutEditor);
    return writable && text.trim().isNotEmpty() && (!acceptsClipboardText || acceptsClipboardText(text));
}

void ClipboardMenu::paint(juce::Graphics& g)
{
    g.fillAll(nst::ui::dark);
}

void ClipboardMenu::resized()
{
    nst::ui::layoutInlineActionPair(getLocalBounds(), copyButton, pasteButton);
}
