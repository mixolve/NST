#include "Controls.h"
#include "ValueEditor.h"
#include "ChoicePopup.h"
#include <cmath>

namespace nst::ui
{
void BoxLabel::paint(juce::Graphics& g)
{
    ControlAppearance style;
    style.paint(g,getLocalBounds());
    g.setColour(isEnabled()?style.contentColour():light);g.setFont(getFont());
    if(drawLoopingText(g,uppercaseText(getText()),getLocalBounds().reduced(gap,0),getFont(),getJustificationType()))
        scheduleMarqueeRepaint(*this,marqueePending);
}

BoxTextEditor::BoxTextEditor()
{
    setMouseCursor(juce::MouseCursor::NormalCursor);
    setColour(juce::TextEditor::highlightColourId, juce::Colours::transparentBlack);
    setColour(juce::TextEditor::highlightedTextColourId, black);
}

void BoxTextEditor::setHorizontalTextInset(int pixels)
{
    // JUCE reserves two additional pixels at the right edge of TextEditor text.
    setBorder(juce::BorderSize<int>(1, juce::jmax(0, pixels),
                                    1, juce::jmax(0, pixels - 2)));
    setIndents(0, 0);
    repaint();
}

void BoxTextEditor::paintOverChildren(juce::Graphics& g)
{
    ControlAppearance style(false,editing?0.0f:hover.amount(isEnabled() && isMouseHovering(*this)),editing);
    if (editing)
    {
        juce::TextEditor::paintOverChildren(g);
        style.paintFrame(g,getLocalBounds());
        return;
    }
    style.paint(g,getLocalBounds());
    g.setColour(isEnabled()?style.contentColour():light);
    g.setFont(font());
    g.drawText(juce::TextEditor::getText(),getLocalBounds().reduced(gap,0),juce::Justification::centred,false);
}

void BoxTextEditor::setText(const juce::String& text, bool sendTextChangeMessage)
{
    rawText = uppercaseText(text);
    juce::TextEditor::setText(rawText, sendTextChangeMessage);
}

juce::String BoxTextEditor::getText() const
{
    return rawText;
}

void BoxTextEditor::insertTextAtCaret(const juce::String& text)
{
    juce::TextEditor::insertTextAtCaret(uppercaseText(text));
}

void BoxTextEditor::updateHover()
{
    setColour(juce::TextEditor::backgroundColourId,dark);
    setColour(juce::TextEditor::textColourId,isEnabled()?white:light);
    applyColourToAllText(isEnabled()?white:light);
    repaint();
}

void BoxTextEditor::mouseEnter(const juce::MouseEvent& event)
{
    updateHover();
    juce::TextEditor::mouseEnter(event);
}

void BoxTextEditor::mouseExit(const juce::MouseEvent& event)
{
    updateHover();
    juce::TextEditor::mouseExit(event);
}

void BoxTextEditor::focusGained(FocusChangeType cause)
{
    if (! editing)
        juce::TextEditor::setText(uppercaseText(rawText), false);
    editing = true;
    setMouseCursor(juce::MouseCursor::NormalCursor);
    updateHover();
    juce::TextEditor::focusGained(cause);
    if(!isCurrentlyModal(false)) enterModalState(true,nullptr,false);
}

void BoxTextEditor::inputAttemptWhenModal()
{
    auto* root=getTopLevelComponent();
    auto* clicked=root->getComponentAt(root->getLocalPoint(nullptr,juce::Desktop::getMousePosition()));
    if (isEmptyValueBackground(clicked)) finishEditing(true);
    else grabKeyboardFocus();
}

void BoxTextEditor::finishEditing(bool commit)
{
    if(!editing) return;
    const auto previous=rawText;
    if(commit) rawText=uppercaseText(juce::TextEditor::getText());
    editing=false;
    exitModalState(0);
    hover.inherit(isEnabled() && isMouseHovering(*this));
    juce::TextEditor::setText(rawText,false);
    updateHover(); giveAwayKeyboardFocus();
    if(previous!=rawText && onTextChange) onTextChange();
}
void BoxTextEditor::enablementChanged()
{
    if(!isEnabled()) finishEditing(false);
    updateHover();
}
bool BoxTextEditor::keyPressed(const juce::KeyPress& key)
{
    if(editing && (key==juce::KeyPress::escapeKey || key==juce::KeyPress::returnKey))
    { finishEditing(key==juce::KeyPress::returnKey); return true; }
    return CopyPasteTextEditor::keyPressed(key);
}

BoxComboBox::BoxComboBox()
{
    setEditableText(false);
    setJustificationType(juce::Justification::centred);
    setScrollWheelEnabled(false);
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
}

void BoxComboBox::showPopup()
{
    if (! isEnabled())
        return;

    updateHover();

    popup.reset();
    juce::StringArray choices;
    std::vector<bool> enabled;
    std::vector<int> ids;
    int selected=-1;
    for (juce::PopupMenu::MenuItemIterator it(*getRootMenu(), true); it.next();)
    {
        const auto& item=it.getItem();
        if (item.isSeparator || item.itemID == 0) continue;
        if (item.itemID == getSelectedId()) selected=choices.size();
        choices.add(item.text); enabled.push_back(item.isEnabled); ids.push_back(item.itemID);
    }
    if (choices.isEmpty()) return;
    auto* scope=getTopLevelComponent();
    auto menu=std::make_unique<ChoicePopup>(scope->getLocalArea(this,getLocalBounds()),choices,enabled,selected,
        [safe=juce::Component::SafePointer<BoxComboBox>(this),ids](int index) {
            if (safe && index>=0 && index<static_cast<int>(ids.size())) safe->setSelectedId(ids[static_cast<size_t>(index)]);
        }, [safe=juce::Component::SafePointer<BoxComboBox>(this)] {
            if (safe) { safe->hidePopup(); safe->popup.reset(); safe->updateHover(); }
        });
    scope->addAndMakeVisible(*menu); menu->setBounds(scope->getLocalBounds()); menu->toFront(false);
    auto* modal=menu.get(); popup=std::move(menu); modal->enterModalState(false,nullptr,false);
}

void BoxComboBox::updateHover()
{
    setColour(juce::ComboBox::textColourId,white);
    repaint();
}

void BoxComboBox::mouseEnter(const juce::MouseEvent& event)
{
    updateHover();
    juce::ComboBox::mouseEnter(event);
}

void BoxComboBox::mouseExit(const juce::MouseEvent& event)
{
    updateHover();
    juce::ComboBox::mouseExit(event);
}

void PassiveStatusLine::setText(const juce::String& text)
{
    const auto next = text.toUpperCase();
    if (displayText == next)
        return;
    displayText = next;
    updateScroll();
    repaint();
}

void PassiveStatusLine::paint(juce::Graphics& g)
{
    g.setColour(light); g.drawRect(getLocalBounds(),lineWidth);
    g.setColour(white); g.setFont(font());
    const auto scrolling=drawLoopingText(g,displayText,getLocalBounds().reduced(gap,0),font(),juce::Justification::centredLeft);
    if(scrolling) startTimerHz(60); else stopTimer();
}
void PassiveStatusLine::resized() { updateScroll(); repaint(); }
int PassiveStatusLine::textWidth() const { return getTextPixelWidth(font(),displayText); }
void PassiveStatusLine::updateScroll() { if(textWidth()>getWidth()-2*gap) startTimerHz(60); else stopTimer(); }
void PassiveStatusLine::timerCallback() { repaint(); }

TablerIconToggleButton::TablerIconToggleButton(const juce::String& iconName)
    : juce::ToggleButton(iconName), iconImage(loadTablerIcon(iconName,iconGlyphSize)) {}

void TablerIconToggleButton::paintButton(juce::Graphics& g, bool, bool down)
{
    const auto selected = isEnabled() && getToggleState();
    const auto amount=hover.amount(isEnabled() && (isMouseHovering(*this) || down));
    ControlAppearance style(selected,amount);style.paint(g,getLocalBounds());

    if (iconImage.isValid())
    {
        juce::DrawableImage icon;
        icon.setImage(iconImage);
        icon.setOverlayColour(!isEnabled()?light:style.contentColour());
        icon.drawWithin(g, getLocalBounds()
                           .withSizeKeepingCentre(static_cast<int>(iconGlyphSize),
                                                  static_cast<int>(iconGlyphSize))
                           .toFloat(),
                        juce::RectanglePlacement::centred, 1.0f);
    }
}

void ResultDragButton::mouseDown(const juce::MouseEvent& event)
{
    dragStarted = false;
    juce::TextButton::mouseDown(event);
}

void ResultDragButton::mouseDrag(const juce::MouseEvent& event)
{
    juce::TextButton::mouseDrag(event);
    if (isEnabled() && ! dragStarted && event.getDistanceFromDragStart() >= 4)
    {
        dragStarted = true;
        if (onBeginDrag)
            onBeginDrag();
    }
}

}
