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
    ChunkSplit()
    {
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

    std::function<void(int)> onChange;

private:
    void resized() override
    {
        auto area = getLocalBounds();
        for (size_t i = 0; i < buttons.size(); ++i)
        {
            buttons[i].setBounds(area.removeFromLeft(
                (area.getWidth() - static_cast<int>(buttons.size() - i - 1) * lineWidth)
                / static_cast<int>(buttons.size() - i)));
            area.removeFromLeft(lineWidth);
        }
    }

    std::array<InlineActionButton, splitChunkCounts.size()> buttons { {
        InlineActionButton(""), InlineActionButton(""), InlineActionButton("")
    } };
    int chunkCount = 1;
};
}
