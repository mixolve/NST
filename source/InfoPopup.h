#pragma once

#include <JuceHeader.h>

#include <functional>
#include <memory>

std::unique_ptr<juce::Component> makeInfoPopup(std::function<void()> onClose);
