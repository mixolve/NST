#include "ParameterControl.h"
#include "ControlHelp.h"

namespace nst::ui
{
ParameterControl::Caption::Caption(NumericValueBox& valueIn)
    : value(valueIn), hover(valueIn)
{
    setInterceptsMouseClicks(false, false);
    setWantsKeyboardFocus(false);
}

void ParameterControl::Caption::paintButton(juce::Graphics& g, bool, bool)
{
    const auto enabled = isEnabled();
    const auto keepValue = enabled && value.keepsValueVisible();
    const auto reset = enabled && value.isResetReady();
    const auto pressed = enabled && value.isPressed() && !keepValue && !reset;
    const auto hovered = enabled && hover.amount(isMouseHovering(value)
        && getLocalBounds().contains(getLocalPoint(nullptr, juce::Desktop::getMousePosition()))) > 0.5f;
    const auto inverted = keepValue || reset || hovered;
    g.setColour(tileCaptionFill(enabled, pressed, inverted));
    g.fillRect(getLocalBounds());
    g.setColour(tileCaptionInk(enabled, pressed, inverted));

    const auto caption = reset ? juce::String("RESET?")
        : keepValue || pressed || hovered ? value.getDisplayText() : getButtonText();
    if (drawTileCaption(g, caption, getLocalBounds()))
        scheduleMarqueeRepaint(*this, marqueePending);
}

ParameterControl::ParameterControl(const juce::String& name, juce::Slider& sliderIn,
                                   std::optional<double> resetValue, const juce::String& caption)
    : slider(sliderIn), value(sliderIn)
{
    setName(name);
    slider.setName(name);
    setInterceptsMouseClicks(false, true);
    title.setButtonText(caption.isEmpty() ? name : caption);
    if (resetValue.has_value())
        value.onReset = [this, reset = *resetValue]
        {
            slider.setValue(reset, juce::sendNotificationSync);
            refresh();
        };
    value.onAppearanceChanged = [this] { title.repaint(); };
    value.onEditorVisibilityChanged = [this](bool editing) { title.setVisible(!editing); };
    addAndMakeVisible(value);
    addAndMakeVisible(title);
    refresh();
}

ParameterControl::~ParameterControl()
{
    value.onEditorVisibilityChanged = nullptr;
    value.onAppearanceChanged = nullptr;
}

void ParameterControl::resized()
{
    const auto bounds = getLocalBounds();
    value.setBounds(bounds);
    title.setBounds(tileCaptionBounds(bounds, true, bottomControl != nullptr));
    if (bottomControl != nullptr)
        bottomControl->setBounds(tileBottomActionBounds(bounds));
}

void ParameterControl::setBottomControl(juce::Component& control)
{
    if (bottomControl != nullptr)
        removeChildComponent(bottomControl.getComponent());
    bottomControl = &control;
    value.setHasBottomAction();
    addAndMakeVisible(control);
    resized();
}

void ParameterControl::setRandomAction(std::function<void()> action)
{
    randomAction = std::make_unique<InlineActionButton>("RANDOM");
    randomAction->setTooltip("Randomize " + getName());
    ControlHelp::describe(*randomAction, "RANDOM. ASSIGNS A NEW VALUE TO " + getName() + ".");
    randomAction->onClick = std::move(action);
    setBottomControl(*randomAction);
}

void ParameterControl::setRandomActionEnabled(bool enabled)
{
    if (randomAction != nullptr)
        randomAction->setEnabled(enabled);
}

void ParameterControl::refresh()
{
    value.repaint();
    title.repaint();
}

void ParameterControl::enablementChanged() { value.setInteractionEnabled(isEnabled()); }
}
