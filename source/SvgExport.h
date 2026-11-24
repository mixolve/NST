#pragma once
#include <JuceHeader.h>

namespace nst::svg_export
{
juce::String render(juce::Component& component);
void chooseFile(juce::Component& component);
#if JUCE_MAC
void* installKeyboardShortcut(juce::Component& component);
void removeKeyboardShortcut(void* monitor);
#endif
}
