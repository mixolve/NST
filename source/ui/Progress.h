#pragma once

#include "ui/Buttons.h"

namespace nst::ui
{
class RenderProgress final : public juce::Component
{
public:
    RenderProgress();
    void setText(juce::String);
    void paint(juce::Graphics&) override;
    void resized() override;
    void setFullSource(bool fullSource);

    void setScopeEnabled(bool enabled);
    std::function<void(bool)> onScopeChange;

private:
    void selectScope(bool fullSource);
    InlineActionButton source { "SRC", true };
    InlineActionButton item { "ITEM", true };
    juce::String text { "00" };
};
}
