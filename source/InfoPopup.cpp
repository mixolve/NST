#include "InfoPopup.h"
#include "ControlHelp.h"
#include "Controls.h"

#include <BinaryData.h>

#include <cmath>
#include <vector>

namespace
{
void paintAboutText(juce::Graphics& graphics, juce::Rectangle<int> bounds, const juce::TextLayout& layout)
{
    const auto area = bounds.toFloat();
    const auto strip = juce::Justification(juce::Justification::centred)
        .appliedToRectangle({ layout.getWidth(), layout.getHeight() }, area)
        .getSmallestIntegerContainer();
    graphics.setColour(nst::ui::light);
    graphics.fillRect(strip.expanded(nst::ui::gap, 0));
    layout.draw(graphics, area);
}

class MarkdownLinkRow final : public juce::Component
{
public:
    MarkdownLinkRow(const juce::String& title, const juce::String& url, std::function<void()> onClick)
        : link(title, juce::URL {})
    {
        setPaintingIsUnclipped(true);
        setInterceptsMouseClicks(false, true);
        const auto font = nst::ui::font();
        link.setFont(font, false);
        link.setJustificationType(juce::Justification::centred);
        link.setColour(juce::HyperlinkButton::textColourId, juce::Colours::transparentBlack);
        link.setWantsKeyboardFocus(false);
        link.setMouseClickGrabsKeyboardFocus(false);
        link.setSize(1, nst::ui::controlHeight);
        link.changeWidthToFitText();
        link.onClick = std::move(onClick);
        nst::ui::ControlHelp::describe(link, url == "nst://licenses"
            ? juce::String("LICENSES. OPENS THE BUNDLED LICENCES IN YOUR DEFAULT BROWSER.")
            : title + ". OPENS THIS LINK IN YOUR DEFAULT BROWSER.");
        addAndMakeVisible(link);

        juce::AttributedString attributed(title);
        attributed.setFont(font);
        attributed.setColour(nst::ui::background);
        attributed.setJustification(juce::Justification::centred);
        layout.createLayout(attributed, 10000.0f);
    }

    void paint(juce::Graphics& graphics) override { paintAboutText(graphics, getLocalBounds(), layout); }
    void resized() override { link.setBounds(link.getBounds().withCentre(getLocalBounds().getCentre())); }

private:
    juce::HyperlinkButton link;
    juce::TextLayout layout;
};

class TextRow final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit TextRow(juce::String content) : text(std::move(content))
    {
        setPaintingIsUnclipped(true);
        setWantsKeyboardFocus(false);
        setMouseClickGrabsKeyboardFocus(false);
    }

    std::function<void()> onClick;

    void setText(const juce::String& content)
    {
        text = content;
        cachedWidth = -1;
        repaint();
    }

    void mouseUp(const juce::MouseEvent& event) override
    {
        if (event.mods.isLeftButtonDown() && getLocalBounds().contains(event.getPosition()) && onClick)
            onClick();
    }

    int preferredHeight(int width) const
    {
        updateLayout(width);
        return juce::jmax(nst::ui::controlHeight,
                          juce::roundToInt(std::ceil(layout.getHeight())));
    }

    void paint(juce::Graphics& g) override
    {
        updateLayout(getWidth());
        paintAboutText(g, getLocalBounds(), layout);
    }

private:
    void updateLayout(int width) const
    {
        if (width == cachedWidth)
            return;
        juce::AttributedString attributed(nst::ui::uppercaseText(text));
        attributed.setFont(nst::ui::font());
        attributed.setColour(nst::ui::background);
        attributed.setJustification(juce::Justification::centred);
        attributed.setWordWrap(juce::AttributedString::byWord);
        layout.createLayout(attributed, static_cast<float>(juce::jmax(1, width)));
        cachedWidth = width;
    }

    juce::String text;
    mutable juce::TextLayout layout;
    mutable int cachedWidth = -1;
};

class DocumentView final : public juce::Component
{
public:
    DocumentView() { setOpaque(true); }

    std::function<void(const juce::String&)> onLink;

    void setMarkdown(const juce::String& markdown)
    {
        rows.clear();
        for (const auto& rawLine : juce::StringArray::fromLines(markdown))
        {
            auto line = rawLine.trim();
            if (line.isEmpty())
                continue;

            while (line.startsWithChar('#'))
                line = line.substring(1).trimStart();

            juce::String title, url;
            const auto separator = line.indexOf("](");
            if (line.startsWithChar('[') && separator > 1 && line.endsWithChar(')'))
            {
                title = line.substring(1, separator).trim();
                url = line.substring(separator + 2, line.length() - 1).trim();
            }
            else if (line.startsWithIgnoreCase("https://") || line.startsWithIgnoreCase("http://"))
            {
                url = line;
                title = line.fromFirstOccurrenceOf("://", false, false).upToFirstOccurrenceOf("/", false, false);
            }

            if (url.isNotEmpty())
            {
                auto link = std::make_unique<MarkdownLinkRow>(nst::ui::uppercaseText(title), url, [this, url]
                {
                    if (onLink)
                        onLink(url);
                });
                addAndMakeVisible(*link);
                rows.push_back({ std::move(link), nst::ui::controlHeight });
            }
            else
            {
                auto text = std::make_unique<TextRow>(line);
                if (line.containsChar('@'))
                {
                    juce::String address;
                    for (const auto& token : juce::StringArray::fromTokens(line, " \t", ""))
                        if (token.containsChar('@'))
                        {
                            address = token.trimCharactersAtStart("(").trimCharactersAtEnd("),.;:");
                            break;
                        }
                    if (address.isNotEmpty())
                    {
                        text->setTooltip("CLICK TO COPY");
                        nst::ui::ControlHelp::describe(*text, "FEEDBACK. CLICK TO COPY THE EMAIL ADDRESS.");
                        text->setMouseCursor(juce::MouseCursor::PointingHandCursor);
                        juce::Component::SafePointer<TextRow> safeText(text.get());
                        text->onClick = [safeText, email = address.toLowerCase(), original = line, token = address]
                        {
                            juce::SystemClipboard::copyTextToClipboard(email);
                            if (safeText == nullptr)
                                return;
                            const auto padding = juce::jmax(0, token.length() - juce::String("COPIED").length());
                            const auto copied = juce::String::repeatedString(" ", padding / 2) + "COPIED"
                                + juce::String::repeatedString(" ", padding - padding / 2);
                            safeText->setText(original.replace(token, copied));
                            juce::Timer::callAfterDelay(1200, [safeText, original]
                            {
                                if (safeText != nullptr)
                                    safeText->setText(original);
                            });
                        };
                    }
                }
                addAndMakeVisible(*text);
                rows.push_back({ std::move(text), 0 });
            }
        }
        resized();
    }

    int contentHeight(int width) const
    {
        auto height = nst::ui::gap;
        const auto contentWidth = juce::jmax(1, width - 2 * nst::ui::gap);
        for (const auto& row : rows)
            height += rowHeight(row, contentWidth) + nst::ui::gap;
        return height - (rows.empty() ? 0 : nst::ui::gap);
    }

    void paint(juce::Graphics& g) override { g.fillAll(nst::ui::panelBackground); }

    void resized() override
    {
        auto area = getLocalBounds().reduced(nst::ui::gap, 0).withTrimmedBottom(nst::ui::gap);
        for (auto& row : rows)
        {
            row.component->setBounds(area.removeFromTop(rowHeight(row, area.getWidth())));
            area.removeFromTop(nst::ui::gap);
        }
    }

private:
    struct Row
    {
        std::unique_ptr<juce::Component> component;
        int fixedHeight = 0;
    };

    static int rowHeight(const Row& row, int width)
    {
        if (auto* text = dynamic_cast<TextRow*>(row.component.get()))
            return text->preferredHeight(width);
        return row.fixedHeight;
    }

    std::vector<Row> rows;
};

class AboutScrollStyle final : public juce::LookAndFeel_V4
{
public:
    void drawScrollbar(juce::Graphics& graphics, juce::ScrollBar&, int x, int y, int width, int height,
                       bool vertical, int thumbStart, int thumbSize, bool hovered, bool held) override
    {
        graphics.setColour(nst::ui::panelBackground);
        graphics.fillRect(x, y, width, height);
        graphics.setColour(held ? nst::ui::white : hovered ? nst::ui::light : nst::ui::dark);
        if (vertical)
            graphics.fillRect(x, y + thumbStart, width, thumbSize);
        else
            graphics.fillRect(x + thumbStart, y, thumbSize, height);
    }
};

class InfoPopup final : public juce::Component
{
public:
    explicit InfoPopup(std::function<void()> onCloseIn)
        : onClose(std::move(onCloseIn))
    {
        setWantsKeyboardFocus(true);
        setInterceptsMouseClicks(true, true);
        nst::ui::ControlHelp::setScope(*this);
        viewport.setName("about-viewport");
        viewport.setWantsKeyboardFocus(false);
        viewport.setViewedComponent(&document, false);
        viewport.setScrollBarsShown(true, false, false, false);
        viewport.setScrollBarThickness(12);
        viewport.getVerticalScrollBar().setLookAndFeel(&scrollStyle);
        nst::ui::ControlHelp::describe(viewport.getVerticalScrollBar(), "VERTICAL SCROLLBAR. DRAG TO SCROLL THE DOCUMENT.");
        viewport.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::never);
        addAndMakeVisible(viewport);
        back.onClick = [this] { close(); };
        nst::ui::ControlHelp::describe(back, "BACK. RETURNS TO THE PLUGIN CONTROLS.");
        addAndMakeVisible(back);
        document.onLink = [this] (const juce::String& url)
        {
            if (url == "nst://about")
                showDocument(BinaryData::about_md, BinaryData::about_mdSize);
            else if (url == "nst://licenses")
                openDocument("licenses.md", BinaryData::licenses_md, BinaryData::licenses_mdSize);
            else if (url.startsWithIgnoreCase("https://") || url.startsWithIgnoreCase("http://"))
                juce::URL(url).launchInDefaultBrowser();
        };
        showDocument(BinaryData::about_md, BinaryData::about_mdSize);
    }

    ~InfoPopup() override
    {
        viewport.getVerticalScrollBar().setLookAndFeel(nullptr);
        viewport.setViewedComponent(nullptr, false);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(nst::ui::panelBackground);
    }

    void resized() override
    {
        using namespace nst::ui;
        const auto area = getLocalBounds().reduced(gap, 0).withTrimmedBottom(gap);
        back.setBounds(area.withWidth(tileSize).withHeight(tileSize));
        viewport.setBounds(area.reduced(tileStep, 0));
        for (int pass = 0; pass < 2; ++pass)
        {
            const auto width = juce::jmax(1, viewport.getMaximumVisibleWidth());
            document.setSize(width, juce::jmax(viewport.getHeight(), document.contentHeight(width)));
        }
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
        {
            close();
            return true;
        }
        return false;
    }

private:
    static void openDocument(const char* name, const void* data, int size)
    {
        const auto directory = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("mixolve-nst");
        if (directory.createDirectory().failed())
            return;
        const auto file = directory.getChildFile(name);
        file.setReadOnly(false);
        if (size == 0 ? file.create().failed() : ! file.replaceWithData(data, static_cast<size_t>(size)))
            return;
        file.setReadOnly(true);
        juce::URL(file).launchInDefaultBrowser();
    }

    void showDocument(const char* data, int size)
    {
        document.setMarkdown(juce::String::fromUTF8(data, size));
        resized();
        viewport.setViewPosition(0, 0);
    }

    void close()
    {
        if (! closePending)
        {
            closePending = true;
            juce::MessageManager::callAsync(onClose);
        }
    }

    DocumentView document;
    AboutScrollStyle scrollStyle;
    juce::Viewport viewport;
    nst::ui::RailButton back { "BACK" };
    std::function<void()> onClose;
    bool closePending = false;
};
}

std::unique_ptr<juce::Component> makeInfoPopup(std::function<void()> onClose)
{
    return std::make_unique<InfoPopup>(std::move(onClose));
}
