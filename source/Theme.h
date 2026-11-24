#pragma once

#include <JuceHeader.h>
#include "ControlAppearance.h"
#include <functional>
#include <vector>
#include <map>
#include <memory>
#include "HoverAnimation.h"
#include "UppercaseText.h"

namespace nst::ui
{
inline const juce::Colour black { 0xff000000 };
inline const juce::Colour white { 0xffffffff };
inline const juce::Colour dark { 0xff444444 };
inline const juce::Colour light { 0xffbbbbbb };
inline constexpr float fontSize = 22.0f;
inline constexpr int gap = 8;
inline constexpr int lineWidth = 1;
inline constexpr int controlHeight = 30;
inline constexpr int iconControlSize = 30; // Every icon-only control is 30 x 30.
inline constexpr float iconGlyphSize = 18.0f;
inline constexpr int editorWidth = 420;
static_assert(iconControlSize == controlHeight);

bool isMouseHovering(const juce::Component&) noexcept;
juce::Font font();
juce::Image loadTablerIcon(const juce::String&, float);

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

    // Every text run goes through Graphics::drawText so readouts share the same
    // glyph rasterisation (and therefore the same weight) as the rest of the UI.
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

inline int readoutVerticalOffset()
{
    // Centre the visible numeric outlines on whole pixels. Filling glyph
    // outlines at a fractional offset spreads the antialiasing and makes the
    // readouts look lighter than the same font elsewhere, so the correction is
    // applied as an integer translation of the text bounds instead. Use one
    // numeric reference for every value, so changing digits or opening the
    // controller cannot move the baseline.
    static const auto offset = []
    {
        juce::GlyphArrangement reference;
        reference.addLineOfText(font(), "0123456789", 0.0f, 0.0f);
        juce::Path outlines;
        reference.createPath(outlines);
        if (outlines.isEmpty()) return 0;
        return juce::roundToInt(reference.getBoundingBox(0, reference.getNumGlyphs(), false).getCentreY()
            - outlines.getBounds().getCentreY());
    }();
    return offset;
}

// A painted field places its text itself, while JUCE's inline text editor has
// its own (surprising) vertical placement rules. Lay the editor out, measure
// where it really draws the text line, then translate it until that line's
// centre lands where the painted text was drawn, so the text does not move when
// editing starts.
inline void alignInlineEditorText(juce::TextEditor& editor,
                                  const juce::Rectangle<int>& bounds,
                                  const int paintedTextCentreY)
{
    editor.setBounds(bounds);

    const juce::Range<int> range { 0, editor.getTotalNumChars() };

    if (range.isEmpty())
        return;

    const auto textBounds = editor.getTextBounds(range).getBounds();

    if (textBounds.isEmpty())
        return;

    editor.setBounds(bounds.translated(0, paintedTextCentreY - textBounds.getCentreY()));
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



class LookAndFeel final : public juce::LookAndFeel_V4, private juce::ComponentListener
{
public:
    LookAndFeel();
    ~LookAndFeel() override;

    float hoverAmount(juce::Component&, bool);
    juce::Typeface::Ptr getTypefaceForFont(const juce::Font&) override;
    juce::Font getTextButtonFont(juce::TextButton&, int) override;
    juce::Font getLabelFont(juce::Label&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override;
    void getIdealPopupMenuItemSizeWithOptions(const juce::String&, bool isSeparator,
                                              int standardMenuItemHeight, int& idealWidth,
                                              int& idealHeight,
                                              const juce::PopupMenu::Options&) override;
    void drawPopupMenuItemWithOptions(juce::Graphics&, const juce::Rectangle<int>&,
                                      bool isHighlighted, const juce::PopupMenu::Item&,
                                      const juce::PopupMenu::Options&) override;
    juce::Label* createSliderTextBox(juce::Slider&) override;

    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&,
                              bool highlighted, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawLinearSlider(juce::Graphics&, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          juce::Slider::SliderStyle, juce::Slider&) override;
    void drawProgressBar(juce::Graphics&, juce::ProgressBar&, int width, int height,
                         double progress, const juce::String& text) override;
    void drawComboBox(juce::Graphics&, int width, int height, bool down,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox&) override;
    void drawPopupMenuBackground(juce::Graphics&, int width, int height) override;
    int getMenuWindowFlags() override;
    void preparePopupMenuWindow(juce::Component&) override;
    int getPopupMenuBorderSizeWithOptions(const juce::PopupMenu::Options&) override;
    juce::CaretComponent* createCaretComponent(juce::Component* owner) override;
    void drawTextEditorOutline(juce::Graphics&, int width, int height,
                               juce::TextEditor&) override;
private:
    void componentBeingDeleted(juce::Component&) override;
    struct HoverEntry { juce::Component::SafePointer<juce::Component> component; std::unique_ptr<HoverAnimation> animation; };
    std::vector<HoverEntry> hovers;
    void repaintMarquee(juce::Component&);
    std::map<juce::Component*,std::shared_ptr<bool>> buttonMarqueePending;
};
}
