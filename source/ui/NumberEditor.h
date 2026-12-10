#pragma once

#include "ui/RangeDrag.h"
#include "ui/TextEditor.h"

class ValueEditor final : public CopyPasteTextEditor
{
public:
    void setIndicatorAnchor(juce::Component* anchor) { indicatorAnchor = anchor; }

private:
    bool keepsEditOnClick(const juce::MouseEvent& event) const override
    {
        auto* anchor = indicatorAnchor.getComponent();
        return anchor != nullptr && event.originalComponent == anchor
            && nst::ui::tileRailBounds(anchor->getLocalBounds()).contains(
                event.getEventRelativeTo(anchor).getPosition());
    }

    juce::Component::SafePointer<juce::Component> indicatorAnchor;
};
