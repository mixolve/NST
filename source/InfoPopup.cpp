#include "InfoPopup.h"
#include "Theme.h"

#include <BinaryData.h>

#include <cmath>
#include <vector>

namespace
{
class TextRow final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit TextRow(juce::String content) : text(std::move(content))
    {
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
        layout.draw(g, getLocalBounds().toFloat());
    }

private:
    void updateLayout(int width) const
    {
        if (width == cachedWidth)
            return;
        juce::AttributedString attributed(nst::ui::uppercaseText(text));
        attributed.setFont(nst::ui::font());
        attributed.setColour(nst::ui::white);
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

            const auto separator = line.indexOf("](");
            if (line.startsWithChar('[') && separator > 1 && line.endsWithChar(')'))
            {
                const auto title = line.substring(1, separator).toUpperCase();
                const auto url = line.substring(separator + 2, line.length() - 1);
                auto link = std::make_unique<juce::HyperlinkButton>(title, juce::URL {});
                link->setFont(nst::ui::font(), false);
                link->setWantsKeyboardFocus(false);
                link->setMouseClickGrabsKeyboardFocus(false);
                link->setJustificationType(juce::Justification::centred);
                link->setColour(juce::HyperlinkButton::textColourId, nst::ui::white);
                link->onClick = [this, url]
                {
                    if (onLink)
                        onLink(url);
                };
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
        auto height = rows.empty() ? 0 : static_cast<int>(rows.size() - 1) * nst::ui::gap;
        const auto contentWidth = juce::jmax(1, width);
        for (const auto& row : rows)
        {
            height += rowHeight(row, contentWidth);
        }
        return height;
    }

    void resized() override
    {
        const auto contentWidth = juce::jmax(1, getWidth());
        auto y = 0;
        for (auto& row : rows)
        {
            const auto height = rowHeight(row, contentWidth);
            if (row.component != nullptr)
                row.component->setBounds(0, y, contentWidth, height);
            y += height + nst::ui::gap;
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

class InfoPopup final : public juce::Component
{
public:
    explicit InfoPopup(std::function<void()> onCloseIn)
        : onClose(std::move(onCloseIn))
    {
        setWantsKeyboardFocus(true);
        setInterceptsMouseClicks(true, true);
        viewport.setViewedComponent(&document, false);
        viewport.setScrollBarsShown(false, false);
        viewport.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::never);
        addAndMakeVisible(viewport);
        ok.setButtonText("OK");
        ok.onClick = [this] { close(); };
        addAndMakeVisible(ok);
        document.onLink = [this] (const juce::String& url)
        {
            if (url == "nst://about")
                showDocument(BinaryData::about_md, BinaryData::about_mdSize);
            else if (url == "nst://manual")
                openDocument("manual.md", BinaryData::manual_md, BinaryData::manual_mdSize);
            else if (url == "nst://licenses")
                openDocument("licenses.md", BinaryData::licenses_md, BinaryData::licenses_mdSize);
            else if (url.startsWithIgnoreCase("https://"))
                juce::URL(url).launchInDefaultBrowser();
        };
        showDocument(BinaryData::about_md, BinaryData::about_mdSize);
    }

    ~InfoPopup() override
    {
        viewport.setViewedComponent(nullptr, false);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(nst::ui::black);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(nst::ui::gap);
        ok.setBounds(area.removeFromBottom(nst::ui::controlHeight));
        area.removeFromBottom(nst::ui::gap);
        viewport.setBounds(area);
        document.setSize(area.getWidth(),
                         juce::jmax(area.getHeight(), document.contentHeight(area.getWidth())));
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
    juce::Viewport viewport;
    juce::TextButton ok;
    std::function<void()> onClose;
    bool closePending = false;
};
}

std::unique_ptr<juce::Component> makeInfoPopup(std::function<void()> onClose)
{
    return std::make_unique<InfoPopup>(std::move(onClose));
}
