#pragma once
#include <JuceHeader.h>

struct ControlAppearance
{
    ControlAppearance(bool activeIn=false,float hoverIn=0.0f)
        : active(activeIn),hover(hoverIn) {}

    bool active=false;
    float hover=0.0f;
    bool fillVisible=true, normalFrameVisible=true;
    juce::Colour normalFill=juce::Colour(0xff444444),activeFill=juce::Colour(0xffffffff);
    juce::Colour normalContent=juce::Colour(0xffffffff),normalBorder=juce::Colour(0xffbbbbbb);
    juce::Colour activeBorder=juce::Colour(0xff444444);

    juce::Colour backgroundColour() const
    {
        return active ? activeFill.interpolatedWith(juce::Colour(0xff444444), hover)
                      : normalFill.interpolatedWith(juce::Colour(0xffbbbbbb), hover);
    }

    juce::Colour contentColour() const
    {
        const juce::Colour ink { 0xff222222 };
        return active ? ink.interpolatedWith(juce::Colours::white, hover)
                      : normalContent.interpolatedWith(ink, hover);
    }

    void paintBackground(juce::Graphics& g,juce::Rectangle<int> bounds) const
    {
        if(!fillVisible && !active) return;
        g.setColour(backgroundColour());g.fillRect(bounds);
    }
    void paintBackground(juce::Graphics& g,const juce::Path& shape) const
    {
        if(!fillVisible && !active) return;
        g.setColour(backgroundColour());g.fillPath(shape);
    }
    void paintFrame(juce::Graphics& g,juce::Rectangle<int> bounds) const
    {
        juce::Path contour;contour.addRectangle(bounds.toFloat());paintFrame(g,contour);
    }
    void paintFrame(juce::Graphics& g,const juce::Path& contour) const
    {
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(contour);
        if(normalFrameVisible) {
            g.setColour(active ? activeBorder : normalBorder);
            g.strokePath(contour,juce::PathStrokeType(2.0f)); // 1px inside.
        }

    }
    void paint(juce::Graphics& g,juce::Rectangle<int> bounds) const
    { paintBackground(g,bounds);paintFrame(g,bounds); }
    void paint(juce::Graphics& g,const juce::Path& shape) const
    { paintBackground(g,shape);paintFrame(g,shape); }
};

