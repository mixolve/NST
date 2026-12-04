#pragma once

#include <JuceHeader.h>

#include <functional>
#include <memory>

std::unique_ptr<juce::Component> makeAboutPage(std::function<void()> onClose);
