#include "ui/Style.h"

#include <BinaryData.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace nst::ui
{
namespace
{
juce::Typeface::Ptr uiTypeface()
{
    static const auto typeface = juce::Typeface::createSystemTypefaceFor(
        BinaryData::IosevkaCharonMonoBold_ttf,
        static_cast<size_t>(BinaryData::IosevkaCharonMonoBold_ttfSize));
    return typeface;
}

}


bool isMouseHovering(const juce::Component& component) noexcept
{
    const auto& desktop=juce::Desktop::getInstance();
    if(desktop.getNumDraggingMouseSources()>0) return false;
    for(const auto& source:desktop.getMouseSources())
        if(source.isMouse() && const_cast<juce::Component&>(component).reallyContains(
            component.getLocalPoint(nullptr,source.getScreenPosition()),true)) return true;
    return false;
}

void paintFrame(juce::Graphics& g, juce::Rectangle<int> bounds, juce::Colour colour)
{
    const juce::Graphics::ScopedSaveState saved(g);
    juce::Path contour;
    contour.addRectangle(bounds.toFloat());
    g.reduceClipRegion(contour);
    g.setColour(colour);
    g.strokePath(contour, juce::PathStrokeType(2.0f));
}

void paintTileFrame(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    g.setColour(dark);
    g.fillRect(bounds);
    paintFrame(g, bounds, light);
}

void paintTileRail(juce::Graphics& g, juce::Rectangle<int> rail, juce::Rectangle<int> marker,
                   bool enabled)
{
    g.setColour(light);
    g.fillRect(rail.withY(rail.getCentreY()).withHeight(lineWidth));
    g.setColour(enabled ? light : disabled);
    g.fillRect(marker);
}

bool drawTileCaption(juce::Graphics& g, const juce::String& source,
                     juce::Rectangle<int> bounds, bool preferTwoLines)
{
    if (bounds.isEmpty()) return false;

    auto text = uppercaseText(source);
    auto type = font();
    const auto lineHeight = juce::jmin(juce::roundToInt(type.getHeight()), bounds.getHeight());
    type = type.withHeight(static_cast<float>(lineHeight));
    const auto maxLines = juce::jlimit(1, 2, bounds.getHeight() / lineHeight);
    if (maxLines > 1 && !text.containsChar('\n'))
    {
        const auto compound = text.containsChar('-') && juce::CharacterFunctions::isLetter(text[0]);
        const auto words = juce::StringArray::fromTokens(compound ? text.replaceCharacter('-', ' ') : text, " ", "");
        if (words.size() > 1 && (preferTwoLines || compound
            || getTextPixelWidth(type, text) > bounds.getWidth()))
        {
            auto bestWidth = std::numeric_limits<int>::max();
            for (int split = 1; split < words.size(); ++split)
            {
                const auto left = words.joinIntoString(" ", 0, split);
                const auto right = words.joinIntoString(" ", split);
                const auto width = juce::jmax(getTextPixelWidth(type, left), getTextPixelWidth(type, right));
                if (width < bestWidth)
                {
                    bestWidth = width;
                    text = left + "\n" + right;
                }
            }
        }
        else if (preferTwoLines && words.size() == 1
            && getTextPixelWidth(type, text) > bounds.getWidth())
        {
            // Divide long unspaced values into two preview lines.
            const auto split = text.length() / 2;
            text = text.substring(0, split) + "\n" + text.substring(split);
        }
    }

    const auto lines = juce::StringArray::fromLines(text);
    const auto count = juce::jmin(maxLines, lines.size());
    auto y = bounds.getCentreY() - count * lineHeight / 2;
    auto scrolling = false;
    g.setFont(type);
    for (int index = 0; index < count; ++index)
    {
        const auto line = bounds.withY(y).withHeight(lineHeight);
        scrolling = drawLoopingText(g, lines[index], line, type) || scrolling;
        y += lineHeight;
    }
    return scrolling;
}

juce::Colour tileCaptionFill(bool enabled, bool active, bool hovered)
{
    return !enabled ? disabled : active ? white : hovered ? panelBackground : light;
}

juce::Colour tileCaptionInk(bool enabled, bool active, bool hovered)
{
    return enabled && !active && hovered ? white : background;
}

juce::Font font()
{
    if (auto typeface = uiTypeface())
        return juce::Font(juce::FontOptions(typeface).withHeight(fontSize));
    return juce::Font(juce::FontOptions("Iosevka Charon Mono", "Bold", fontSize));
}

void paintInlineAction(juce::Graphics& g, juce::Rectangle<int> bounds,
                              const juce::String& text, bool enabled, bool active, bool highlighted)
{
    if (bounds.getWidth() <= 2 || bounds.getHeight() <= 2)
        return;

    g.setColour(highlighted ? panelBackground : tileCaptionFill(enabled, active, false));
    g.fillRect(bounds);
    g.setColour(highlighted ? white : background);
    drawInlineActionText(g, bounds, text);
}

void drawInlineActionText(juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& text)
{
    if (bounds.getWidth() <= 2 || bounds.getHeight() <= 2)
        return;

    const auto zone = bounds.reduced(1).toFloat();
    const auto typeface = font();
    juce::GlyphArrangement reference, glyphs;
    reference.addLineOfText(typeface, "H", 0.0f, 0.0f);
    glyphs.addLineOfText(typeface, text, 0.0f, 0.0f);
    juce::Path cap, ink;
    reference.createPath(cap);
    glyphs.createPath(ink);
    const auto shape = ink.getBounds();
    if (shape.isEmpty() || cap.isEmpty())
        return;

    const auto capBounds = cap.getBounds();
    const auto scale = juce::jmin(zone.getHeight() / capBounds.getHeight(), zone.getWidth() / shape.getWidth());
    g.fillPath(ink, juce::AffineTransform::scale(scale)
        .translated(zone.getCentreX() - shape.getCentreX() * scale,
                    zone.getCentreY() - capBounds.getCentreY() * scale));
}
}
