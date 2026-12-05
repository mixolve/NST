#include "ui/Status.h"
#include "ui/Style.h"

namespace nst::ui
{
juce::String formatRenderElapsed(double seconds)
{
    const auto tenths = static_cast<juce::int64>(seconds * 10.0);
    const auto wholeSeconds = tenths / 10;
    const auto hours = wholeSeconds / 3600;
    const auto minutes = (wholeSeconds / 60) % 60;
    const auto prefix = hours > 0 ? juce::String(hours).paddedLeft('0', 2) + ":" : juce::String();
    return prefix + juce::String(minutes).paddedLeft('0', 2)
        + ":" + juce::String(wholeSeconds % 60).paddedLeft('0', 2) + "." + juce::String(tenths % 10);
}

void PassiveStatusLine::setText(const juce::String& text)
{
    const auto next = text.toUpperCase();
    if (displayText == next)
        return;
    displayText = next;
    updateScroll();
    repaint();
}

void PassiveStatusLine::paint(juce::Graphics& g)
{
    g.fillAll(white);
    g.setColour(background);
    g.setFont(font());
    drawLoopingText(g, displayText, getLocalBounds().reduced(gap, 0), g.getCurrentFont());
}

void PassiveStatusLine::resized() { updateScroll(); repaint(); }

void PassiveStatusLine::updateScroll()
{
    if (getTextPixelWidth(font(), displayText) > getLocalBounds().reduced(gap, 0).getWidth())
        startTimerHz(60);
    else
        stopTimer();
}

void PassiveStatusLine::timerCallback() { repaint(); }
}
