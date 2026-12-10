#pragma once

#include <array>

#include "render/Limits.h"
#include "ui/Buttons.h"
#include "ui/Help.h"

namespace nst::ui
{
class ChunkSplit final : public juce::Component
{
public:
    InlineActionButton help { "?", true };

    ChunkSplit()
    {
        help.setClickingTogglesState(true);
        ControlHelp::describe(help, "?. TOGGLES CONTROL HELP. HOVER OVER A CONTROL TO SEE ITS EXPLANATION.");
        addAndMakeVisible(help);
        setInterceptsMouseClicks(false, true);
        for (size_t i = 0; i < buttons.size(); ++i)
        {
            const auto count = splitChunkCounts[i];
            auto& button = buttons[i];
            button.setButtonText("/" + juce::String(count));
            button.setName("split-" + juce::String(count));
            ControlHelp::describe(button, "SPLIT INTO " + juce::String(count)
                + " BLOCKS. CLICK AGAIN TO RENDER AS ONE BLOCK.");
            button.onClick = [this, count]
            {
                setChunkCount(chunkCount == count ? 1 : count);
                if (onChange)
                    onChange(chunkCount);
            };
            addAndMakeVisible(button);
        }
    }

    void setChunkCount(int count)
    {
        chunkCount = count;
        for (size_t i = 0; i < buttons.size(); ++i)
            buttons[i].setToggleState(count == splitChunkCounts[i], juce::dontSendNotification);
    }

    void setSplitEnabled(bool enabled)
    {
        for (auto& button : buttons)
            button.setEnabled(enabled);
    }

    std::function<void(int)> onChange;

private:
    void resized() override
    {
        auto area = getLocalBounds();
        constexpr auto cellCount = static_cast<int>(splitChunkCounts.size()) + 1;
        const auto availableWidth = juce::jmax(0, area.getWidth() - (cellCount - 1) * tileInnerGap);
        for (int i = 0; i < cellCount; ++i)
        {
            const auto cellWidth = availableWidth * (i + 1) / cellCount
                - availableWidth * i / cellCount;
            if (i < static_cast<int>(buttons.size()))
                buttons[static_cast<size_t>(i)].setBounds(area.removeFromLeft(cellWidth));
            else
                help.setBounds(area.removeFromLeft(cellWidth));
            if (i + 1 < cellCount)
                area.removeFromLeft(tileInnerGap);
        }
    }

    std::array<InlineActionButton, splitChunkCounts.size()> buttons { {
        InlineActionButton(""), InlineActionButton(""), InlineActionButton("")
    } };
    int chunkCount = 1;
};
}
