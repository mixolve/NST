#include "ui/Progress.h"
#include "ui/Help.h"
#include "ui/Style.h"

namespace nst::ui
{
RenderProgress::RenderProgress()
{
    setInterceptsMouseClicks(false, true);
    source.setName("render-scope-source");
    item.setName("render-scope-item");
    ControlHelp::describe(source, "SRC. RENDERS THE FULL ARA SOURCE.");
    ControlHelp::describe(item, "ITEM. RENDERS THE ITEM RANGE.");
    source.onClick = [this] { selectScope(true); };
    item.onClick = [this] { selectScope(false); };
    addAndMakeVisible(source);
    addAndMakeVisible(item);
    setFullSource(true);
}

void RenderProgress::setText(juce::String value)
{
    if (text == value)
        return;

    text = std::move(value);
    repaint();
}

void RenderProgress::resized()
{
    auto strip = tileBottomActionBounds(getLocalBounds());
    source.setBounds(strip.removeFromLeft(strip.getWidth() / 2));
    strip.removeFromLeft(lineWidth);
    item.setBounds(strip);
}

void RenderProgress::setFullSource(bool fullSource)
{
    source.setToggleState(fullSource, juce::dontSendNotification);
    item.setToggleState(!fullSource, juce::dontSendNotification);
}

void RenderProgress::setScopeEnabled(bool enabled)
{
    source.setEnabled(enabled);
    item.setEnabled(enabled);
}

void RenderProgress::selectScope(bool fullSource)
{
    if (source.getToggleState() == fullSource)
        return;

    setFullSource(fullSource);
    if (onScopeChange)
        onScopeChange(fullSource);
}

void RenderProgress::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds();
    const auto caption = tileCaptionBounds(bounds, false, true);
    paintTileFrame(g, bounds);
    g.setColour(light);
    g.fillRect(caption);
    g.setColour(background);
    drawTileCaption(g, text, caption);
}
}
