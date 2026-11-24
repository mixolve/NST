#include "Theme.h"
#include "Controls.h"

#include <BinaryData.h>

#include <algorithm>
#include <cmath>

namespace nst::ui
{
namespace
{
juce::Typeface::Ptr uiTypeface()
{
    static const auto typeface = juce::Typeface::createSystemTypefaceFor(
        BinaryData::IosevkaCharonMonoMedium_ttf,
        static_cast<size_t>(BinaryData::IosevkaCharonMonoMedium_ttfSize));
    return typeface;
}

}


bool isMouseHovering(const juce::Component& component) noexcept
{
    const auto& desktop=juce::Desktop::getInstance();
    if(desktop.getNumDraggingMouseSources()>0) return false;
    for(const auto& source:desktop.getMouseSources())
        if(source.isMouse() && const_cast<juce::Component&>(component).reallyContains(
            component.getLocalPoint(nullptr,source.getScreenPosition()),true)) return true;
    return false;
}

juce::Font font()
{
    if (auto typeface = uiTypeface())
        return juce::Font(juce::FontOptions(typeface).withHeight(fontSize));
    return juce::Font(juce::FontOptions("Iosevka Charon Mono", "Medium", fontSize));
}

juce::Image loadTablerIcon(const juce::String& iconName,float pointSize)
{
    for(int index=0;index<BinaryData::namedResourceListSize;++index)
    {
        if(juce::String(BinaryData::originalFilenames[index])!=iconName+".svg") continue;
        int size=0; const auto* data=BinaryData::getNamedResource(BinaryData::namedResourceList[index],size);
        if(auto drawable=juce::Drawable::createFromImageData(data,static_cast<size_t>(size)))
        {
            const auto pixels=juce::jmax(1,juce::roundToInt(pointSize*4));
            juce::Image image(juce::Image::ARGB,pixels,pixels,true); juce::Graphics g(image);
            drawable->drawWithin(g,image.getBounds().toFloat(),juce::RectanglePlacement::centred,1);
            image.getProperties()->set("nst-source-svg",juce::String::fromUTF8(data,size));
            return image;
        }
    }
    return {};
}
LookAndFeel::LookAndFeel()
{
    if (auto typeface = uiTypeface())
        setDefaultSansSerifTypeface(typeface);

    setColour(juce::Label::textColourId, white);
    setColour(juce::Label::backgroundColourId, dark);
    setColour(juce::Label::outlineColourId, light);
    setColour(juce::TextButton::buttonColourId, dark);
    setColour(juce::TextButton::buttonOnColourId, light);
    setColour(juce::TextButton::textColourOffId, white);
    setColour(juce::TextButton::textColourOnId, black);
    setColour(juce::ToggleButton::textColourId, white);
    setColour(juce::ToggleButton::tickColourId, white);
    setColour(juce::ToggleButton::tickDisabledColourId, light);

    setColour(juce::Slider::backgroundColourId, black);
    setColour(juce::Slider::trackColourId, dark);
    setColour(juce::Slider::thumbColourId, white);
    setColour(juce::Slider::textBoxTextColourId, white);
    setColour(juce::Slider::textBoxBackgroundColourId, black);
    setColour(juce::Slider::textBoxHighlightColourId, light);
    setColour(juce::Slider::textBoxOutlineColourId, light);

    setColour(juce::TextEditor::backgroundColourId, dark);
    setColour(juce::TextEditor::textColourId, white);
    setColour(juce::TextEditor::highlightColourId, light);
    setColour(juce::TextEditor::highlightedTextColourId, black);
    setColour(juce::TextEditor::outlineColourId, light);
    setColour(juce::TextEditor::focusedOutlineColourId, light);
    setColour(juce::TextEditor::shadowColourId, black);
    setColour(juce::CaretComponent::caretColourId, white);

    setColour(juce::ComboBox::backgroundColourId, dark);
    setColour(juce::ComboBox::textColourId, white);
    setColour(juce::ComboBox::outlineColourId, light);
    setColour(juce::ComboBox::buttonColourId, dark);
    setColour(juce::ComboBox::arrowColourId, white);
    setColour(juce::ComboBox::focusedOutlineColourId, light);
    setColour(juce::PopupMenu::backgroundColourId, black);
    setColour(juce::PopupMenu::textColourId, white);
    setColour(juce::PopupMenu::headerTextColourId, light);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, light);
    setColour(juce::PopupMenu::highlightedTextColourId, black);

    setColour(juce::ProgressBar::backgroundColourId, dark);
    setColour(juce::ProgressBar::foregroundColourId, light);
}

LookAndFeel::~LookAndFeel()
{
    for (auto& entry:hovers) if (entry.component) entry.component->removeComponentListener(this);
    for(auto& entry:buttonMarqueePending) entry.first->removeComponentListener(this);
    hovers.clear();
}
void LookAndFeel::componentBeingDeleted(juce::Component& component)
{
    buttonMarqueePending.erase(&component);
    std::erase_if(hovers,[&](const auto& entry) { return entry.component.getComponent()==&component; });
}
float LookAndFeel::hoverAmount(juce::Component& component,bool active)
{
    const auto* button=dynamic_cast<juce::Button*>(&component);
    active=component.isEnabled() && (isMouseHovering(component) || (button!=nullptr && button->isDown()));
    for (auto& entry:hovers) if (entry.component.getComponent()==&component) return entry.animation->amount(active);
    component.addComponentListener(this);
    hovers.push_back({&component,std::make_unique<HoverAnimation>(component)});
    return hovers.back().animation->amount(active);
}
void LookAndFeel::repaintMarquee(juce::Component& component)
{
    auto& pending=buttonMarqueePending[&component];
    if(!pending) { pending=std::make_shared<bool>(false); component.addComponentListener(this); }
    if(*pending || !component.isShowing()) return;
    *pending=true;
    juce::Timer::callAfterDelay(16,[safe=juce::Component::SafePointer<juce::Component>(&component),pending] {
        *pending=false; if(safe) safe->repaint();
    });
}
juce::CaretComponent* LookAndFeel::createCaretComponent(juce::Component* owner)
{ auto* caret=new juce::CaretComponent(owner); caret->setColour(juce::CaretComponent::caretColourId,white); return caret; }

juce::Typeface::Ptr LookAndFeel::getTypefaceForFont(const juce::Font& requested)
{
    if (auto typeface = uiTypeface())
        return typeface;
    return juce::LookAndFeel_V4::getTypefaceForFont(requested);
}

juce::Font LookAndFeel::getTextButtonFont(juce::TextButton&, int)
{
    return font();
}

juce::Font LookAndFeel::getLabelFont(juce::Label& label)
{
    juce::ignoreUnused(label);
    return font();
}

juce::Font LookAndFeel::getComboBoxFont(juce::ComboBox&)
{
    return font();
}

void LookAndFeel::positionComboBoxText(juce::ComboBox& box, juce::Label& label)
{
    label.setBounds(1, 1, box.getWidth() - 2, box.getHeight() - 2);
    label.setFont(font());
}

juce::Font LookAndFeel::getPopupMenuFont()
{
    return font();
}

void LookAndFeel::getIdealPopupMenuItemSizeWithOptions(
    const juce::String& text, bool isSeparator, int, int& idealWidth,
    int& idealHeight, const juce::PopupMenu::Options& options)
{
    if (isSeparator)
    {
        idealWidth = 0;
        idealHeight = lineWidth;
        return;
    }
    if (auto* target = options.getTargetComponent())
        idealWidth = juce::jmax(1, target->getWidth()
            - 2 * getPopupMenuBorderSizeWithOptions(options));
    else
        idealWidth = juce::GlyphArrangement::getStringWidthInt(font(), uppercaseText(text))
            + 2 * gap;
    idealHeight = controlHeight;
}

void LookAndFeel::drawPopupMenuItemWithOptions(
    juce::Graphics& g, const juce::Rectangle<int>& area, bool highlighted,
    const juce::PopupMenu::Item& item, const juce::PopupMenu::Options&)
{
    if (item.isSeparator)
    {
        g.setColour(light);
        g.fillRect(area.withHeight(lineWidth).withCentre(area.getCentre()));
        return;
    }

    const auto bounds=area.reduced(1,0);
    ControlAppearance style(item.isEnabled && item.isTicked,item.isEnabled && highlighted?1.0f:0.0f);
    style.normalFrameVisible=false;style.paint(g,bounds);
    g.setColour(white);g.fillRect(bounds.getX(),bounds.getBottom()-1,bounds.getWidth(),1);
    g.setColour(item.isEnabled?style.contentColour():light);g.setFont(font());
    g.drawText(uppercaseText(item.text),bounds.reduced(gap,1),juce::Justification::centred,false);

}

juce::Label* LookAndFeel::createSliderTextBox(juce::Slider& slider)
{
    auto* label = juce::LookAndFeel_V4::createSliderTextBox(slider);
    label->setFont(font());
    return label;
}

void LookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                       const juce::Colour&, bool highlighted, bool down)
{
    ControlAppearance style(button.isEnabled() && button.getToggleState(),hoverAmount(button,button.isEnabled() && (down || highlighted)));
    style.paint(g,button.getLocalBounds());
}

void LookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button,
                                 bool highlighted, bool down)
{
    g.setFont(font());
    const auto isTitle = static_cast<bool>(button.getProperties()["nstParameterTitle"]);
    ControlAppearance appearance(button.isEnabled() && button.getToggleState(),hoverAmount(button,button.isEnabled() && (down || highlighted)));
    g.setColour(button.isEnabled()?appearance.contentColour():light);
    if(drawLoopingText(g,uppercaseText(button.getButtonText()),button.getLocalBounds().reduced(gap,0),font(),
        isTitle ? juce::Justification::centredLeft : juce::Justification::centred))
        repaintMarquee(button);
}

void LookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                                   bool highlighted, bool down)
{
    ControlAppearance appearance(button.isEnabled() && button.getToggleState(),hoverAmount(button,button.isEnabled() && (highlighted || down)));
    appearance.paint(g,button.getLocalBounds());g.setFont(font());
    g.setColour(button.isEnabled()?appearance.contentColour():light);
    g.drawText(uppercaseText(button.getButtonText()),button.getLocalBounds().reduced(gap,0),juce::Justification::centred,false);
}

void LookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                                   float sliderPos, float minSliderPos, float maxSliderPos,
                                   juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearHorizontal)
    {
        juce::LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos,
                                              minSliderPos, maxSliderPos, style, slider);
        return;
    }
    const auto mid = y + height / 2;
    const auto position = juce::jlimit(x, x + width,
                                       static_cast<int>(std::round(sliderPos)));
    g.setColour(dark);
    g.fillRect(x, mid, width, lineWidth);
    g.setColour(light);
    g.fillRect(x, mid, position - x, lineWidth);
    g.setColour(slider.isEnabled() ? white : light);
    g.fillRect(position, mid - gap, lineWidth, 2 * gap);
}

void LookAndFeel::drawProgressBar(juce::Graphics& g, juce::ProgressBar& bar, int width, int height,
                                  double progress, const juce::String& text)
{
    g.setColour(black);
    g.fillRect(0, 0, width, height);
    const auto interior = juce::Rectangle<int>(1, 1, juce::jmax(0, width - 2),
                                               juce::jmax(0, height - 2));
    const auto progressWidth = juce::roundToInt(
        juce::jlimit(0.0, 1.0, progress) * interior.getWidth());
    if (progressWidth > 0)
    {
        g.setColour(light);
        g.fillRect(interior.withWidth(progressWidth));
    }
    g.setColour(light);
    g.drawRect(0, 0, width, height, lineWidth);
    if (text.isNotEmpty())
    {
        const auto display=uppercaseText(text);
        const auto bounds=juce::Rectangle<int>(gap,0,juce::jmax(1,width-2*gap),height);
        juce::Graphics::ScopedSaveState clip(g); g.reduceClipRegion(interior.reduced(gap-1,0));
        g.setColour(white); g.setFont(font());
        if(drawLoopingText(g,display,bounds,font())) repaintMarquee(bar);
        if(progressWidth>0) { juce::Graphics::ScopedSaveState saved(g); g.reduceClipRegion(interior.withWidth(progressWidth));
            g.setColour(black); drawLoopingText(g,display,bounds,font()); }

    }
}

void LookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool,
                               int, int, int, int, juce::ComboBox& box)
{
    auto* styledBox=dynamic_cast<BoxComboBox*>(&box);
    ControlAppearance style(false,styledBox?styledBox->hoverAmount():hoverAmount(box,box.isEnabled() && isMouseHovering(box)));
    box.setColour(juce::ComboBox::textColourId,box.isEnabled()?style.contentColour():light);
    style.paint(g,juce::Rectangle<int>(0,0,width,height));
}

void LookAndFeel::drawPopupMenuBackground(juce::Graphics& g, int width, int height)
{
    g.setColour(black);
    g.fillRect(0, 0, width, height);
    g.setColour(white);
    g.drawRect(0,0,width,height,1);
}

int LookAndFeel::getMenuWindowFlags()
{
#if JUCE_WINDOWS
    // A menu already paints its own frame. Separate shadow windows can appear
    // before the menu content during Windows peer creation.
    return 0;
#else
    return juce::LookAndFeel_V4::getMenuWindowFlags();
#endif
}

void LookAndFeel::preparePopupMenuWindow(juce::Component& window)
{
#if JUCE_WINDOWS
    // Menus are small; GDI avoids the first-show Direct2D swap-chain setup.
    if (auto* peer = window.getPeer())
        peer->setCurrentRenderingEngine(0);
#else
    juce::ignoreUnused(window);
#endif
}

int LookAndFeel::getPopupMenuBorderSizeWithOptions(const juce::PopupMenu::Options&)
{
    return 1;
}

void LookAndFeel::drawTextEditorOutline(juce::Graphics& g,int width,int height,juce::TextEditor& editor)
{
    const auto focused=editor.hasKeyboardFocus(true) && !editor.isReadOnly();
    const auto colour=editor.findColour(focused?juce::TextEditor::focusedOutlineColourId:juce::TextEditor::outlineColourId);
    ControlAppearance style(false,0.0f,focused && !colour.isTransparent());
    style.normalFrameVisible=!colour.isTransparent();style.normalBorder=colour;
    style.paintFrame(g,juce::Rectangle<int>(0,0,width,height));
}
}
