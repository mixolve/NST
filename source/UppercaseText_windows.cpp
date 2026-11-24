#include "UppercaseText.h"
#include <windows.h>
#include <vector>

namespace nst::ui
{
juce::String uppercaseText(const juce::String& text)
{
    if (text.isEmpty())
        return text;
    const auto input = text.toWideCharPointer();
    const auto count = LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, input, -1,
                                    nullptr, 0, nullptr, nullptr, 0);
    if (count == 0)
        return text;
    std::vector<wchar_t> output(static_cast<size_t>(count));
    if (LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, input, -1,
                      output.data(), count, nullptr, nullptr, 0) == 0)
        return text;
    return juce::String(output.data());
}
}
