#import <Foundation/Foundation.h>

#include "UppercaseText.h"

namespace nst::ui
{
juce::String uppercaseText(const juce::String& text)
{
    // Foundation applies Unicode case mappings independently of the C locale.
    NSString* value = [NSString stringWithUTF8String:text.toRawUTF8()];
    return juce::String::fromUTF8(value.uppercaseString.UTF8String);
}
}
