#pragma once

#include <JuceHeader.h>
#include "ui/HoverAnimation.h"
#include "ui/Uppercase.h"

namespace nst::ui
{
inline const juce::Colour background { 0xff222222 };
inline const juce::Colour panelBackground { 0xff666666 };
inline const juce::Colour disabled { 0xff888888 };
inline const juce::Colour white { 0xffffffff };
inline const juce::Colour dark { 0xff444444 };
inline const juce::Colour light { 0xffbbbbbb };
inline constexpr float fontSize = 22.0f;
inline constexpr int gap = 8;
inline constexpr int lineWidth = 1;
inline constexpr int controlHeight = 30;
inline constexpr int readoutHeight = 24;
inline constexpr int tileSize = 80;
inline constexpr int tileStep = tileSize + gap;
inline constexpr int tileColumns = 5;
inline constexpr int editorWidth = tileColumns * tileStep + gap;
inline constexpr int windowMoveHeight = 2 * gap;
inline constexpr int editorHeight = windowMoveHeight + 4 * tileSize + readoutHeight + 5 * gap;

inline constexpr int tileInset = 3;
inline constexpr int tileInnerGap = 2;
inline constexpr int tileCaptionHeight = 44;
inline constexpr int tileMarkerSize = (tileSize - tileCaptionHeight) / 2 - tileInset - tileInnerGap;

inline juce::Rectangle<int> tileRailBounds(juce::Rectangle<int> bounds)
{
    return bounds.reduced(tileInset).withHeight(tileMarkerSize);
}

inline juce::Rectangle<int> tileBottomActionBounds(juce::Rectangle<int> bounds)
{
    return bounds.reduced(tileInset).removeFromBottom(tileMarkerSize);
}

inline void layoutInlineActionPair(juce::Rectangle<int> strip, juce::Component& first,
                                   juce::Component& second)
{
    const auto firstWidth = juce::jmax(0, strip.getWidth() - tileInnerGap) / 2;
    first.setBounds(strip.removeFromLeft(firstWidth));
    strip.removeFromLeft(tileInnerGap);
    second.setBounds(strip);
}

inline juce::Rectangle<int> tileCaptionBounds(juce::Rectangle<int> bounds, bool hasRail = false,
                                             bool hasBottomAction = false)
{
    auto caption = bounds.reduced(tileInset);
    if (hasRail) caption.removeFromTop(tileMarkerSize + tileInnerGap);
    if (hasBottomAction) caption.removeFromBottom(tileMarkerSize + tileInnerGap);
    return caption;
}

inline juce::Rectangle<int> tileMarkerBounds(juce::Rectangle<int> rail, double position)
{
    const auto offset = juce::roundToInt((rail.getWidth() - rail.getHeight())
        * juce::jlimit(0.0, 1.0, position));
    return rail.withX(rail.getX() + offset).withWidth(rail.getHeight());
}

void paintFrame(juce::Graphics&, juce::Rectangle<int>, juce::Colour);
void paintTileFrame(juce::Graphics&, juce::Rectangle<int>);
void paintTileRail(juce::Graphics&, juce::Rectangle<int> rail, juce::Rectangle<int> marker,
                   bool enabled);
void drawInlineActionText(juce::Graphics&, juce::Rectangle<int>, const juce::String&);
void paintInlineAction(juce::Graphics&, juce::Rectangle<int>, const juce::String&,
                       bool enabled, bool active, bool highlighted);
bool drawTileCaption(juce::Graphics&, const juce::String&, juce::Rectangle<int>,
                     bool preferTwoLines = false);

bool isMouseHovering(const juce::Component&) noexcept;
juce::Colour tileCaptionFill(bool enabled, bool active, bool hovered);
juce::Colour tileCaptionInk(bool enabled, bool active, bool hovered);
juce::Font font();

inline int getTextPixelWidth(const juce::Font& font, const juce::String& text)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText(font, text, 0.0f, 0.0f);
    return static_cast<int>(std::ceil(glyphs.getBoundingBox(0, -1, true).getWidth()));
}

inline bool drawLoopingText(juce::Graphics& graphics,
                     const juce::String& text,
                     const juce::Rectangle<int>& bounds,
                     const juce::Font& font,
                     const juce::Justification justification = juce::Justification::centred,
                     const double elapsedSeconds = -1.0)
{
    if (text.isEmpty() || bounds.isEmpty())
        return false;

    // Use the same glyph rasterisation for scrolling and stationary text to preserve its weight.
    const auto drawText = [&](const juce::String& value, juce::Rectangle<float> area,
                              juce::Justification alignment)
    {
        graphics.drawText(value, area, alignment, false);
    };
    const auto textWidth = static_cast<float>(getTextPixelWidth(font, text));

    if (textWidth <= static_cast<float>(bounds.getWidth()))
    {
        drawText(text, bounds.toFloat(), justification);
        return false;
    }

    constexpr auto pixelsPerSecond = 32.0f;
    const auto loopText = text + " :: ";
    const auto loopWidth = static_cast<float>(getTextPixelWidth(font, loopText));
    const auto elapsed = static_cast<float>(elapsedSeconds >= 0.0
        ? elapsedSeconds : juce::Time::getMillisecondCounterHiRes() * 0.001);
    const auto offset = std::fmod(elapsed * pixelsPerSecond, loopWidth);
    const auto textY = static_cast<float>(bounds.getY());
    const auto textHeight = static_cast<float>(bounds.getHeight());
    const auto firstX = static_cast<float>(bounds.getX()) - offset;

    graphics.saveState();
    graphics.reduceClipRegion(bounds);
    drawText(loopText, {firstX, textY, loopWidth + 1.0f, textHeight}, juce::Justification::centredLeft);
    drawText(loopText, {firstX + loopWidth, textY, loopWidth + 1.0f, textHeight}, juce::Justification::centredLeft);
    graphics.restoreState();
    return true;
}

inline void scheduleMarqueeRepaint(juce::Component& component, bool& pending)
{
    if (pending || ! component.isShowing())
        return;

    pending = true;
    juce::Timer::callAfterDelay(16, [safeComponent = juce::Component::SafePointer<juce::Component>(&component), &pending]
    {
        if (safeComponent == nullptr)
            return;

        pending = false;
        safeComponent->repaint();
    });
}
}
