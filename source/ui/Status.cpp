#include "ui/Status.h"
#include "ui/Style.h"

namespace nst::ui
{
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
