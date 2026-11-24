#pragma once
#include "ValueEditor.h"
#include "NumericTextRaster.h"

class NumericValueBox final : public juce::Component, private juce::Slider::Listener
{
public:
    explicit NumericValueBox(juce::Slider& slider) : target(slider)
    {
        setWantsKeyboardFocus(false);
        setMouseClickGrabsKeyboardFocus(false);
        target.addListener(this);
        juce::Desktop::getInstance().addGlobalMouseListener(&external);
    }
    ~NumericValueBox() override
    {
        juce::Desktop::getInstance().removeGlobalMouseListener(&external);
        target.removeListener(this);
        hideEditor(true);
    }
    void setNumericControlEnabled(bool enabled) { numeric=enabled; repaint(); }
    void setInteractionEnabled(bool enabled)
    { if(!enabled) { direct.end(); hideEditor(true); } interactive=enabled; repaint(); }
    void setPromptActive(bool active) { promptActive=active; repaint(); }
    void paint(juce::Graphics& g) override { ControlAppearance().paintBackground(g,getLocalBounds()); }
    void paintOverChildren(juce::Graphics& g) override
    {
        const auto editing=editor!=nullptr || promptActive;
        ControlAppearance style(false,editing?0.0f:hover.amount(interactive && nst::ui::isMouseHovering(*this)),editing);
        style.paintFrame(g,getLocalBounds());
        if(editor || promptActive) return;
        const auto text=nst::ui::uppercaseText(displayTextProvider?displayTextProvider():target.getTextFromValue(target.getValue()));
        const auto textBounds=getLocalBounds().reduced(nst::ui::gap,0);
        const auto elapsed=juce::Time::getMillisecondCounterHiRes()*0.001;
        const auto scrolling=textRaster.prepare(text,getLocalBounds(),textBounds,
            g.getInternalContext().getPhysicalPixelScaleFactor(),elapsed);
        g.setFont(nst::ui::font()); g.setColour(interactive?style.contentColour():nst::ui::light);
        textRaster.draw(g);
        if(scrolling) nst::ui::scheduleMarqueeRepaint(*this,marqueePending);
    }
    void resized() override
    {
        if(editor) nst::ui::alignInlineEditorText(*editor,getLocalBounds(),
            getLocalBounds().getCentreY()+nst::ui::readoutVerticalOffset());
    }
    void enablementChanged() override { setInteractionEnabled(isEnabled()); }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { pressed=false; repaint(); }
    void mouseDown(const juce::MouseEvent& event) override
    {
        if(canAdjust() && event.mods.isCtrlDown()
            && direct.begin(event.getEventRelativeTo(this),getLocalBounds(),target)) return;
        if(event.originalComponent != this || event.mods.isCtrlDown()) return;
        pressed=interactive && event.mods.isLeftButtonDown();
    }
    void mouseDrag(const juce::MouseEvent& event) override
    {
        if(!direct.isActive()) return;
        if(event.mods.isCtrlDown()) direct.drag(event); else direct.end();
    }
    void mouseUp(const juce::MouseEvent& event) override
    {
        if(direct.isActive()) { direct.end(); return; }
        if(event.originalComponent != this) return;
        const auto clicked=pressed && contains(event.getPosition()) && !event.mouseWasDraggedSinceMouseDown();
        pressed=false;
        if(clicked) { if(onClick) onClick(); else showEditor(); }
    }
    void mouseWheelMove(const juce::MouseEvent& event,const juce::MouseWheelDetails& wheel) override
    {
        const auto local=event.getEventRelativeTo(this);
        if(canAdjust() && event.mods.isCtrlDown() && (getLocalBounds().contains(local.getPosition())
            || RangeIndicator::contains(local,getLocalBounds(),target)))
        {
            juce::Slider::ScopedDragNotification gesture(target);
            RangeIndicator::applyWheel(target,event,wheel,wheelRemainder,lastWheelValue);
            return;
        }
        if(event.originalComponent == this) juce::Component::mouseWheelMove(event,wheel);
    }
    bool isBeingEdited() const { return editor!=nullptr; }
    void showEditor()
    {
        if(!interactive || editor || promptActive) return;
        if(auto* text=dynamic_cast<juce::TextEditor*>(juce::Component::getCurrentlyFocusedComponent()))
            if(getTopLevelComponent()->isParentOf(text)) { text->grabKeyboardFocus(); return; }
        hover.inherit(false);
        editor=std::make_unique<ValueEditor>();
        editor->setIndicatorAnchor(this);
        if(numeric) editor->setNumericControl(&target);
        editor->setCachedComponentImage(new NumericEditorRaster(*editor));
        editor->setFont(nst::ui::font());
        editor->setJustification(juce::Justification::centred);
        editor->setColour(juce::TextEditor::textColourId,nst::ui::white);
        editor->setColour(juce::TextEditor::backgroundColourId,juce::Colours::transparentBlack);
        editor->setColour(juce::TextEditor::outlineColourId,juce::Colours::transparentBlack);
        editor->setColour(juce::TextEditor::focusedOutlineColourId,juce::Colours::transparentBlack);
        editor->setText(target.getTextFromValue(target.getValue()),false);
        editor->onReturnKey=[this] { hideEditor(false); };
        editor->onEscapeKey=[this] { hideEditor(true); };
        editor->onBackgroundClick=[this] { hideEditor(editor->getText().trim().isEmpty()); };
        addAndMakeVisible(*editor); resized();
        if(onEditorVisibilityChanged) onEditorVisibilityChanged(true);
        editor->enterModalState(true,nullptr,false); editor->selectAll();
        sliderValueChanged(&target);
    }
    void hideEditor(bool discard)
    {
        if(!editor) return;
        auto closing=std::move(editor);
        const auto text=closing->getText();
        closing->exitModalState(0); closing->setVisible(false);
        hover.inherit(interactive && nst::ui::isMouseHovering(*this));
        if(!discard && text != target.getTextFromValue(target.getValue()))
            target.setValue(juce::jlimit(target.getMinimum(),target.getMaximum(),target.getValueFromText(text)),
                            juce::sendNotificationSync);
        if(onEditorVisibilityChanged) onEditorVisibilityChanged(false);
        sliderValueChanged(&target);
    }
    static void paintRangeIndicators(juce::Graphics& g,juce::Component& root)
    {
        const juce::Graphics::ScopedSaveState saved(g);
        const auto exclude=[&](const auto& self,juce::Component& c)->void
        {
            if(bool(c.getProperties()["rangeIndicatorOccluder"]))
            {
                auto bounds=root.getLocalArea(&c,c.getLocalBounds());
                for(auto* parent=c.getParentComponent();parent && parent!=&root;parent=parent->getParentComponent())
                    bounds=bounds.getIntersection(root.getLocalArea(parent,parent->getLocalBounds()));
                g.excludeClipRegion(bounds); return;
            }
            for(auto* child:c.getChildren()) if(child->isVisible()) self(self,*child);
        };
        exclude(exclude,root);
        const auto visit=[&](const auto& self,juce::Component& c)->void
        {
            const juce::Graphics::ScopedSaveState clip(g);
            if(dynamic_cast<juce::Viewport*>(&c))
            {
                const auto bounds=root.getLocalArea(&c,c.getLocalBounds());
                g.reduceClipRegion(bounds.withTop(bounds.getY()-4));
            }
            if(auto* field=dynamic_cast<NumericValueBox*>(&c))
            {
                if(field->numeric && field->markerVisible())
                    RangeIndicator::paint(g,root.getLocalArea(field,field->getLocalBounds()),field->target,
                        field->interactive?nst::ui::white:nst::ui::light);
                return;
            }
            for(auto* child:c.getChildren()) if(child->isVisible()) self(self,*child);
        };
        visit(visit,root);
    }
    std::function<juce::String()> displayTextProvider;
    std::function<void()> onClick;
    std::function<void(bool)> onEditorVisibilityChanged;
private:
    bool markerVisible() const
    {
        if(!isShowing()) return false;
        for(auto* parent=getParentComponent();parent;parent=parent->getParentComponent())
            if(auto* viewport=dynamic_cast<juce::Viewport*>(parent))
            {
                const auto y=viewport->getLocalArea(this,getLocalBounds()).getY();
                if(y<0 || y>=viewport->getHeight()) return false;
            }
        return true;
    }
    bool canAdjust() const
    {
        return interactive && numeric && !editor && !promptActive && markerVisible()
            && juce::Component::getCurrentlyModalComponent()==nullptr;
    }
    void sliderValueChanged(juce::Slider*) override
    {
        auto* root=getTopLevelComponent();
        root->repaint(root->getLocalArea(this,getLocalBounds().expanded(0,4)));
    }
    class ExternalListener final : public juce::MouseListener
    {
    public:
        explicit ExternalListener(NumericValueBox& field):owner(field) {}
        bool accepts(const juce::MouseEvent& e) const
        { return e.originalComponent && e.originalComponent!=&owner && !owner.isParentOf(e.originalComponent)
            && e.originalComponent->getTopLevelComponent()==owner.getTopLevelComponent(); }
        void mouseDown(const juce::MouseEvent& e) override { if(accepts(e)) owner.mouseDown(e); }
        void mouseDrag(const juce::MouseEvent& e) override { if(accepts(e)) owner.mouseDrag(e); }
        void mouseUp(const juce::MouseEvent& e) override { if(accepts(e)) owner.mouseUp(e); }
        void mouseWheelMove(const juce::MouseEvent& e,const juce::MouseWheelDetails& w) override
        { if(accepts(e)) owner.mouseWheelMove(e,w); }
    private: NumericValueBox& owner;
    } external { *this };
    NumericTextRaster textRaster;
    juce::Slider& target;
    RangeIndicator direct;
    std::unique_ptr<ValueEditor> editor;
    HoverAnimation hover { *this };
    double wheelRemainder=0.0,lastWheelValue=0.0;
    bool numeric=true,interactive=true,promptActive=false,pressed=false,marqueePending=false;
};
