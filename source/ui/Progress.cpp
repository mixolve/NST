#include "ui/Progress.h"
#include "ui/Style.h"

namespace nst::ui
{
RenderProgress::RenderProgress()
{
    setInterceptsMouseClicks(false, false);
}

void RenderProgress::setText(juce::String value)
{
    if (text == value)
        return;

    text = std::move(value);
    repaint();
}

void RenderProgress::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds();
    const auto caption = tileCaptionBounds(bounds);
    paintTileFrame(g, bounds);
    g.setColour(light);
    g.fillRect(caption);
    g.setColour(background);
    drawTileCaption(g, text, caption);
}
}
