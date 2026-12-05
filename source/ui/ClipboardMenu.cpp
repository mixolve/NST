#include "ui/ClipboardMenu.h"

#include "ui/Help.h"
#include "ui/Style.h"

void ClipboardMenu::Panel::paint(juce::Graphics& g)
{
    g.fillAll(nst::ui::panelBackground);
}

ClipboardMenu::ActionButton::ActionButton(const char* label, bool enabled)
    : juce::TextButton(label)
{
    setEnabled(enabled);
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
}

void ClipboardMenu::ActionButton::paintButton(juce::Graphics& g, bool over, bool down)
{
    using namespace nst::ui;
    const auto bounds = getLocalBounds();
    const auto caption = tileCaptionBounds(bounds);
    const auto hovered = hover.amount(isEnabled() && over && !down) > 0.5f;
    paintTileFrame(g, bounds);
    g.setColour(tileCaptionFill(isEnabled(), down, hovered));
    g.fillRect(caption);

    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText(font(), getButtonText(), 0.0f, 0.0f);
    juce::Path ink;
    glyphs.createPath(ink);
    const auto shape = ink.getBounds();
    const auto zone = caption.reduced(lineWidth).toFloat();
    if (shape.isEmpty() || zone.isEmpty())
        return;

    const auto scale = juce::jmin(1.0f, zone.getWidth() / shape.getWidth(),
                                        zone.getHeight() / shape.getHeight());
    g.setColour(tileCaptionInk(isEnabled(), down, hovered));
    g.fillPath(ink, juce::AffineTransform::scale(scale)
        .translated(zone.getCentreX() - shape.getCentreX() * scale,
                    zone.getCentreY() - shape.getCentreY() * scale));
}

ClipboardMenu::ClipboardMenu(juce::Point<int> clickedAt, bool canCopy, bool canPaste, Completion complete)
    : anchor(clickedAt), onComplete(std::move(complete)),
      copyButton("COPY", canCopy), pasteButton("PASTE", canPaste)
{
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
    nst::ui::ControlHelp::setScope(*this);
    getProperties().set("preserveUnderlyingHover", true);
    panel.setInterceptsMouseClicks(false, true);
    panel.setAlpha(0.0f);
    addAndMakeVisible(panel);

    viewport.setViewedComponent(&content, false);
    viewport.setScrollBarsShown(false, true, false, false);
    viewport.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::never);
    viewport.setWantsKeyboardFocus(false);
    viewport.setMouseClickGrabsKeyboardFocus(false);
    panel.addAndMakeVisible(viewport);

    nst::ui::ControlHelp::describe(copyButton, "COPY. COPIES THE SELECTED TEXT.");
    nst::ui::ControlHelp::describe(pasteButton, "PASTE. INSERTS CLIPBOARD TEXT.");
    copyButton.onClick = [this] { close(Action::copy); };
    pasteButton.onClick = [this] { close(Action::paste); };
    content.addAndMakeVisible(copyButton);
    content.addAndMakeVisible(pasteButton);

    reveal.onUpdate = [this]
    {
        panel.setAlpha(static_cast<float>(reveal.value()));
        if (closing && !reveal.isRunning())
            completeClose();
    };
}

void ClipboardMenu::resized()
{
    using namespace nst::ui;
    const auto available = getLocalBounds().reduced(gap);
    if (available.isEmpty())
    {
        panel.setBounds({});
        return;
    }

    constexpr auto compactSize = (tileSize - gap) / 2;
    constexpr auto contentWidth = 2 * compactSize + gap;
    const auto barHeight = contentWidth > available.getWidth() ? viewport.getScrollBarThickness() : 0;
    auto bounds = juce::Rectangle<int>(juce::jmin(available.getWidth(), contentWidth),
                                       juce::jmin(available.getHeight(), compactSize + barHeight));
    bounds.setCentre(anchor);
    panel.setBounds(bounds.constrainedWithin(available));
    viewport.setBounds(panel.getLocalBounds());
    content.setSize(contentWidth, compactSize);
    copyButton.setBounds(0, 0, compactSize, compactSize);
    pasteButton.setBounds(compactSize + gap, 0, compactSize, compactSize);
    if (!opened)
    {
        opened = true;
        reveal.setExpanded(true);
    }
}

void ClipboardMenu::mouseDown(const juce::MouseEvent& event)
{
    if (!panel.getBounds().contains(event.getPosition()))
        close();
}

void ClipboardMenu::close(std::optional<Action> action)
{
    if (closing)
        return;

    closing = true;
    selectedAction = action;
    reveal.setExpanded(false);
    if (!reveal.isRunning())
        completeClose();
}

void ClipboardMenu::completeClose()
{
    if (!onComplete)
        return;

    juce::MessageManager::callAsync([menu = SafePointer<ClipboardMenu>(this),
                                    complete = std::move(onComplete), action = selectedAction]
    {
        if (menu != nullptr)
            complete(action);
    });
}
