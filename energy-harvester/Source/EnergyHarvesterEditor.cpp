#include "EnergyHarvesterEditor.h"
#include "BinaryData.h"
#include "VfdInfo.h"
#include "VfdUiKit.h"
#include "Timing.h"
#include "Presets.h"
#include "Ui/HarvestLights.h"
#include "Ui/PresetRowLayout.h"
#include "Ui/TypeLayout.h"
#include "Ui/PresetSavePanel.h"

namespace {
juce::Colour pink(0xffff52be), pearl(0xffffedf8), ink(0xff39102e), glass(0xff1f1427);
vfd::Theme theme() {return {juce::Colour(0xff280a22),pearl,pink,juce::Colour(0xff764061),juce::Colour(0xffd7abc5),pearl,
    juce::Colour(0xffc7a4b8),ink,juce::Colour(0xff4b163c)};}
// Only the molded key artwork is local; shared INFO owns its page, light and behaviour.
void paintInfoKey(juce::Graphics& g,juce::Rectangle<float> bounds,bool over,bool down,juce::Typeface::Ptr face) {
    juce::Graphics::ScopedSaveState state(g);
    const auto colours=theme();
    const auto scale=juce::jmin(bounds.getWidth()/96.f,bounds.getHeight()/38.f);
    g.addTransform(juce::AffineTransform::scale(scale).translated(
        bounds.getX()+(bounds.getWidth()-96.f*scale)*.5f,bounds.getY()+(bounds.getHeight()-38.f*scale)*.5f));
    const juce::Rectangle<float> socket(1,1,94,36);
    g.setColour(juce::Colours::black.withAlpha(.44f));g.fillRoundedRectangle(socket.translated(0,1),11);
    g.setGradientFill(juce::ColourGradient(colours.socket.darker(.5f),0,1,colours.socket.brighter(.32f),0,37,false));
    g.fillRoundedRectangle(socket,10);
    g.setColour(colours.accent.withAlpha(.25f));g.drawRoundedRectangle(socket.reduced(.5f),10,.8f);
    g.setColour(juce::Colours::black.withAlpha(.73f));g.fillRoundedRectangle({5,4,86,29},8);
    const juce::Rectangle<float> cap(7,5,82,26);
    g.setColour(colours.keyBottom.darker(.7f));g.fillRoundedRectangle(cap.translated(0,3),7);
    const auto top=over?colours.keyTop.brighter(.12f):colours.keyTop;
    g.setGradientFill(juce::ColourGradient(top,0,cap.getY(),colours.keyBottom,0,cap.getBottom(),false));
    g.fillRoundedRectangle(cap,7);
    g.setColour(juce::Colours::white.withAlpha(down?.30f:.75f));g.drawRoundedRectangle(cap.reduced(.65f),6.2f,.8f);
    g.setColour(colours.accent.withAlpha(.24f));g.drawHorizontalLine(static_cast<int>(cap.getBottom()-2),15,81);
    g.setFont(vfd::font(face,12.5f).withExtraKerningFactor(.16f));g.setColour(colours.keyInk);
    g.drawText("INFO",cap.translated(0,-.3f),juce::Justification::centred,false);
    vfd::ui::paintHeld(g,cap,down,7);
}
// The device fills the window: this is the visible part of the 560 x 720 design canvas, inside the shell's
// straight edges (Assets/DeviceShell-fullbleed.png has tightened corners to match).
const juce::Rectangle<float> viewport{21,7,518,691};
constexpr int viewWidth=518,viewHeight=691;
class HarvestButton final:public juce::Button {
public:
    explicit HarvestButton(juce::Typeface::Ptr f):Button("HARVEST"),face(f) {
        setClickingTogglesState(true);setWantsKeyboardFocus(false);setTitle("Harvest");
        setDescription("Launch the selected mode when switched on. Switch off to rearm.");setTooltip(getDescription());
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }
    bool hitTest(int x,int y) override {return juce::Point<float>(float(x),float(y)).getDistanceFrom({120,120})<118;}
    void paintButton(juce::Graphics& g,bool hover,bool down) override {
        const bool on=getToggleState();const float y=29.f;
        auto cap=juce::Rectangle<float>(30,y,180,180);
        g.setColour(juce::Colours::black.withAlpha(.7f));g.fillEllipse(cap.translated(1,4));
        g.setGradientFill(juce::ColourGradient(hover?pearl.brighter(.08f):pearl,70,y,juce::Colour(0xffcbaabc),190,y+180,false));g.fillEllipse(cap);
        g.setColour(juce::Colours::white.withAlpha(.72f));g.drawEllipse(cap.reduced(2),2);
        g.setColour(ink.withAlpha(.12f));g.drawEllipse(cap.reduced(7),1);
        g.setColour(ink);
        for(int i=0;i<3;++i) {juce::Path p;p.startNewSubPath(120,88);p.cubicTo(112,72,122,61,129,65);p.cubicTo(142,70,144,91,132,99);p.closeSubPath();
            p.applyTransform(juce::AffineTransform::rotation(i*juce::MathConstants<float>::twoPi/3,120,100));g.fillPath(p);}
        g.setFont(vfd::font(face,27));g.drawText("HARVEST",36,119,168,36,juce::Justification::centred);
        g.setFont(vfd::font(face,16));g.drawText(on?"ON":"OFF",50,157,140,23,juce::Justification::centred);
        if(down){g.setColour(juce::Colours::black.withAlpha(.14f));g.fillEllipse(cap);}
        if(hasKeyboardFocus(true)){g.setColour(juce::Colours::white);g.drawEllipse(cap.expanded(3),2);}
    }
private:juce::Typeface::Ptr face;
};
// Touchscreen key drawn on the display glass. Small variants serve the page tabs and the setup screen.
class ScreenToggle final:public juce::Button {
public:
    ScreenToggle(const juce::String& name,juce::Typeface::Ptr f,bool mode=false,float textHeight=9.5f):Button(name),face(f),isMode(mode),height(textHeight){
        setClickingTogglesState(true);setWantsKeyboardFocus(false);setTitle(name);setMouseCursor(juce::MouseCursor::PointingHandCursor);}
    juce::String label;   // shown text when it differs from the accessible name
    juce::Rectangle<int> artBounds; // original cap inside an audit-sized hit cell
    void paintButton(juce::Graphics& g,bool hover,bool down) override {
        const auto area=artBounds.isEmpty()?getLocalBounds():artBounds;
        auto b=area.toFloat().reduced(1);const bool on=getToggleState();
        if(isMode){
            g.setColour(ink.withAlpha(.88f));g.fillRoundedRectangle(b,5);
            auto selected=b.withWidth(b.getWidth()*.5f);if(on)selected=selected.translated(selected.getWidth(),0);
            g.setColour(pearl);g.fillRoundedRectangle(selected.reduced(1.5f),3.5f);
            g.setFont(vfd::font(face,10));g.setColour(on?pearl:ink);g.drawText("TIME",area.getX()+1,area.getY(),area.getWidth()/2,area.getHeight(),juce::Justification::centred);
            g.setColour(on?ink:pearl);g.drawText("SYNC",area.getX()+area.getWidth()/2,area.getY(),area.getWidth()/2,area.getHeight(),juce::Justification::centred);
        }else{
            g.setColour(on?pink.withAlpha(.23f):glass);g.fillRoundedRectangle(b,4);
            g.setColour(on?pink:pearl.withAlpha(hover?.65f:.23f));g.drawRoundedRectangle(b,4,1);
            g.setColour(on?pearl:pearl.withAlpha(.66f));
            g.setFont(vfd::font(face,height));
            g.drawText(label.isNotEmpty()?label:getName(),area.reduced(2,0),juce::Justification::centred,false);
            if(on&&area.getHeight()>=22){g.setColour(pink);g.fillRoundedRectangle(b.getX()+9,b.getBottom()-3,b.getWidth()-18,1.5f,.75f);}
        }
        vfd::ui::paintHeld(g,b,down,4);
        if(hasKeyboardFocus(true)){g.setColour(pearl);g.drawRoundedRectangle(b,4,1.5f);}
    }
private:juce::Typeface::Ptr face;bool isMode;float height;
};
// Radio row of screen keys driving one choice (or switch) parameter, undoable as a complete gesture.
class ChoiceRow {
public:
    ChoiceRow(juce::RangedAudioParameter& p,std::vector<ScreenToggle*> keys):buttons(std::move(keys)),attachment(p,[this](float v){show(v);}) {
        for(size_t i=0;i<buttons.size();++i){buttons[i]->setClickingTogglesState(false);buttons[i]->onClick=[this,i]{attachment.setValueAsCompleteGesture(float(i));};}
        attachment.sendInitialUpdate();
    }
private:
    void show(float v){const int index=juce::roundToInt(v);for(size_t i=0;i<buttons.size();++i)buttons[i]->setToggleState(int(i)==index,juce::dontSendNotification);}
    std::vector<ScreenToggle*> buttons;juce::ParameterAttachment attachment;
};
// Readouts retain click-to-type and default reset, and forward relative drags to their slider.
class DragValue final : public juce::Label {
public:
    explicit DragValue(juce::Slider& s):slider(s){setMinimumHorizontalScale(1);}
    void mouseDown(const juce::MouseEvent& e) override {dragged=false;slider.mouseDown(e.getEventRelativeTo(&slider));}
    void mouseDrag(const juce::MouseEvent& e) override {if(e.getDistanceFromDragStart()>3)dragged=true;if(dragged)slider.mouseDrag(e.getEventRelativeTo(&slider));}
    void mouseUp(const juce::MouseEvent& e) override {slider.mouseUp(e.getEventRelativeTo(&slider));if(!dragged)juce::Label::mouseUp(e);}
    void mouseDoubleClick(const juce::MouseEvent& e) override {slider.mouseDoubleClick(e.getEventRelativeTo(&slider));}
private: juce::Slider& slider;bool dragged=false;
};
class FaderLook final:public juce::LookAndFeel_V4 {
public:
    juce::Typeface::Ptr face;
    void drawLinearSlider(juce::Graphics& g,int x,int y,int width,int height,float pos,float,float,juce::Slider::SliderStyle,juce::Slider& s) override {
        auto track=juce::Rectangle<float>(float(x),float(y+height/2-9),float(width),18);
        g.setColour(juce::Colour(0xff301123));g.fillRoundedRectangle(track,9);
        g.setColour(juce::Colour(0xffffaedb));g.fillRoundedRectangle(track.withWidth(juce::jlimit(0.f,float(width),pos-x)),9);
        auto cap=juce::Rectangle<float>(pos-15,float(y+height/2-14),30,28);
        g.setColour(juce::Colours::black.withAlpha(.45f));g.fillRoundedRectangle(cap.translated(1,3),6);
        g.setGradientFill(juce::ColourGradient(pearl,cap.getX(),cap.getY(),juce::Colour(0xffc7a8b5),cap.getX(),cap.getBottom(),false));g.fillRoundedRectangle(cap,6);
        g.setColour(juce::Colours::white.withAlpha(.65f));g.drawRoundedRectangle(cap,6,1);
        for(int i=-2;i<=2;++i){g.setColour(ink.withAlpha(.18f));g.drawVerticalLine(int(pos+i*3),cap.getY()+6,cap.getBottom()-6);}
        if(s.hasKeyboardFocus(true)){g.setColour(juce::Colours::white);g.drawRoundedRectangle(track.expanded(3),11,2);}
    }
    juce::Font getLabelFont(juce::Label&) override {return vfd::font(face,16);}
    juce::Label* createSliderTextBox(juce::Slider& s) override {
        auto* l=new DragValue(s);l->setColour(juce::Label::textColourId,ink);
        l->setColour(juce::Label::backgroundColourId,juce::Colours::transparentBlack);l->setJustificationType(juce::Justification::centredRight);
        // Values stay on the resin fascia, including while typing.
        for(int id:std::array<int,7>{juce::Label::outlineColourId,juce::Label::outlineWhenEditingColourId,
                    juce::Label::backgroundWhenEditingColourId,juce::TextEditor::backgroundColourId,
                    juce::TextEditor::outlineColourId,juce::TextEditor::focusedOutlineColourId,
                    juce::TextEditor::shadowColourId})l->setColour(id,juce::Colours::transparentBlack);
        l->setColour(juce::Label::textWhenEditingColourId,ink);
        l->setColour(juce::TextEditor::textColourId,ink);
        l->setColour(juce::CaretComponent::caretColourId,ink);
        l->setColour(juce::TextEditor::highlightColourId,pink.withAlpha(.35f));
        l->setColour(juce::TextEditor::highlightedTextColourId,ink);return l;
    }
    juce::Slider::SliderLayout getSliderLayout(juce::Slider& s) override {
        juce::Slider::SliderLayout l;auto b=s.getLocalBounds();l.textBoxBounds=b.removeFromRight(74);l.sliderBounds=b.reduced(8,0);return l;
    }
};
// Thin touchscreen slider for the setup screen: pink track, pearl thumb, pearl readout.
class ScreenSliderLook final:public juce::LookAndFeel_V4 {
public:
    juce::Typeface::Ptr face;
    void drawLinearSlider(juce::Graphics& g,int x,int y,int width,int height,float pos,float,float,juce::Slider::SliderStyle,juce::Slider& s) override {
        auto track=juce::Rectangle<float>(float(x),float(y+height/2-3),float(width),6);
        g.setColour(juce::Colour(0xff3d1934));g.fillRoundedRectangle(track,3);
        const bool centred=s.getMinimum()<0;const float zero=centred?float(x)+float(width)*.5f:float(x);
        g.setColour(pink.withAlpha(.85f));g.fillRoundedRectangle(juce::Rectangle<float>(juce::jmin(zero,pos),track.getY(),std::abs(pos-zero),6),3);
        auto thumb=juce::Rectangle<float>(pos-5,float(y+height/2-8),10,16);
        g.setColour(pearl);g.fillRoundedRectangle(thumb,3);g.setColour(ink.withAlpha(.3f));g.drawRoundedRectangle(thumb,3,.8f);
        if(s.hasKeyboardFocus(true)){g.setColour(pearl);g.drawRoundedRectangle(track.expanded(3,5),5,1.2f);}
    }
    juce::Font getLabelFont(juce::Label&) override {return vfd::font(face,10.5f);}
    juce::Label* createSliderTextBox(juce::Slider& s) override {
        auto* l=new DragValue(s);l->setJustificationType(juce::Justification::centredRight);
        for(int id:std::array<int,8>{juce::Label::backgroundColourId,juce::Label::outlineColourId,juce::Label::backgroundWhenEditingColourId,
            juce::Label::outlineWhenEditingColourId,juce::TextEditor::backgroundColourId,juce::TextEditor::outlineColourId,
            juce::TextEditor::focusedOutlineColourId,juce::TextEditor::shadowColourId})l->setColour(id,juce::Colours::transparentBlack);
        for(int id:std::array<int,4>{juce::Label::textColourId,juce::Label::textWhenEditingColourId,juce::TextEditor::textColourId,juce::CaretComponent::caretColourId})l->setColour(id,pearl);
        l->setColour(juce::TextEditor::highlightColourId,pink.withAlpha(.4f));l->setColour(juce::TextEditor::highlightedTextColourId,pearl);return l;
    }
    juce::Slider::SliderLayout getSliderLayout(juce::Slider& s) override {
        juce::Slider::SliderLayout l;auto b=s.getLocalBounds();l.textBoxBounds=b.removeFromRight(70);l.sliderBounds=b.reduced(6,0);return l;
    }
};
// The shared slider covers single-axis motion; this knob retains JUCE's original X-minus-Y drag.
class OutputSlider final : public juce::Slider {
public:
    OutputSlider(){vfd::ui::configureSlider(*this);}
    void mouseDown(const juce::MouseEvent& e) override {if(e.mods.isPopupMenu()||!isEnabled())return;drag.begin(e.position.x-e.position.y,valueToProportionOfLength(getValue()));gesture=std::make_unique<ScopedDragNotification>(*this);}
    void mouseDrag(const juce::MouseEvent& e) override {if(gesture)setValue(proportionOfLengthToValue(drag.drag(e.position.x-e.position.y,e.mods.isShiftDown(),220)),juce::sendNotificationSync);}
    void mouseUp(const juce::MouseEvent&) override {gesture.reset();}
    void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&) override {}
private:vfd::ui::FineDrag drag;std::unique_ptr<ScopedDragNotification> gesture;
};
class OutputLook final:public juce::LookAndFeel_V4 {
public:
    juce::Typeface::Ptr face;
    void drawRotarySlider(juce::Graphics& g,int x,int y,int width,int height,float position,float start,float end,juce::Slider& slider) override {
        const float cx=x+width*.5f,cy=y+height*.5f,r=std::min(width,height)*.405f;
        const auto circle=[&](float radius){return juce::Rectangle<float>(cx-radius,cy-radius,radius*2,radius*2);};
        // A molded circular socket uses the same concentric resin lips as HARVEST and INFO.
        auto bezel=circle(r+8);
        g.setColour(juce::Colour(0xff260a1b).withAlpha(.75f));g.fillEllipse(bezel.translated(0,2));
        juce::ColourGradient resin(juce::Colour(0xffffb2d9),cx-r,cy-r-8,juce::Colour(0xff782048),cx+r,cy+r+8,false);
        resin.addColour(.30,juce::Colour(0xfff451a8));resin.addColour(.56,juce::Colour(0xff922452));resin.addColour(.90,juce::Colour(0xffdc488e));
        g.setGradientFill(resin);g.fillEllipse(bezel);
        g.setColour(pearl.withAlpha(.52f));g.drawEllipse(bezel.reduced(.8f),.8f);
        g.setColour(juce::Colour(0xff3b1029));g.fillEllipse(circle(r+4.5f));
        g.setColour(pink.withAlpha(.6f));g.drawEllipse(circle(r+6),1);
        const float zero=start+(end-start)*.5f,angle=start+(end-start)*position;
        juce::Path track;track.addCentredArc(cx,cy,r+3,r+3,0,start,end,true);
        g.setColour(juce::Colour(0xff9c557c));g.strokePath(track,juce::PathStrokeType(1.2f));
        juce::Path amount;amount.addCentredArc(cx,cy,r+3,r+3,0,std::min(zero,angle),std::max(zero,angle),true);
        g.setColour(juce::Colour(0xffffbee3));g.strokePath(amount,juce::PathStrokeType(1.6f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        auto cap=circle(r);
        g.setColour(juce::Colours::black.withAlpha(.6f));g.fillEllipse(cap.translated(0,1.5f));
        juce::ColourGradient ivory(pearl,cx-r*.4f,cy-r,juce::Colour(0xffb998aa),cx+r*.4f,cy+r,false);
        ivory.addColour(.4,juce::Colour(0xffecd4e0));g.setGradientFill(ivory);g.fillEllipse(cap);
        g.setColour(juce::Colour(0xff9a6c86));g.drawEllipse(cap,.8f);
        g.setColour(pearl.withAlpha(.8f));g.drawEllipse(cap.reduced(1.5f),.8f);
        g.setColour(ink.withAlpha(.18f));g.drawEllipse(cap.reduced(3),.7f);
        const auto tip=juce::Point<float>(cx+std::sin(angle)*r*.77f,cy-std::cos(angle)*r*.77f);
        const auto root=juce::Point<float>(cx+std::sin(angle)*r*.43f,cy-std::cos(angle)*r*.43f);
        g.setColour(ink);g.drawLine({root,tip},2.f);
        if(slider.hasKeyboardFocus(true)){g.setColour(pearl);g.drawEllipse(bezel.expanded(1.5f),1);}
    }
    juce::Font getLabelFont(juce::Label&) override {return vfd::font(face,13);}
    juce::Label* createSliderTextBox(juce::Slider& slider) override {
        auto* label=new DragValue(slider);label->setJustificationType(juce::Justification::centred);
        for(int id:std::array<int,8>{juce::Label::backgroundColourId,juce::Label::outlineColourId,juce::Label::backgroundWhenEditingColourId,
            juce::Label::outlineWhenEditingColourId,juce::TextEditor::backgroundColourId,juce::TextEditor::outlineColourId,
            juce::TextEditor::focusedOutlineColourId,juce::TextEditor::shadowColourId})label->setColour(id,juce::Colours::transparentBlack);
        label->setColour(juce::Label::textColourId,pearl);label->setColour(juce::Label::textWhenEditingColourId,pearl);
        label->setColour(juce::TextEditor::textColourId,pearl);label->setColour(juce::CaretComponent::caretColourId,pearl);
        label->setColour(juce::TextEditor::highlightColourId,pink.withAlpha(.4f));label->setColour(juce::TextEditor::highlightedTextColourId,pearl);return label;
    }
    juce::Slider::SliderLayout getSliderLayout(juce::Slider& slider) override {
        juce::Slider::SliderLayout layout;auto bounds=slider.getLocalBounds();layout.textBoxBounds=bounds.removeFromBottom(22);layout.sliderBounds=bounds.reduced(10,3);return layout;
    }
};
void drawDie(juce::Graphics& g,juce::Rectangle<float> face,juce::Colour colour) {
    g.setColour(colour.withMultipliedAlpha(.16f));g.fillRoundedRectangle(face,2.f);
    g.setColour(colour);g.drawRoundedRectangle(face.reduced(.5f),2.f,1.f);
    const auto c=face.getCentre();const float step=(face.getWidth()-1)*.25f,r=face.getWidth()*.115f;
    const float pips[5][2]{{-1,-1},{1,-1},{0,0},{-1,1},{1,1}};
    for(const auto& p:pips)g.fillEllipse(c.x+p[0]*step-r,c.y+p[1]*step-r,r*2,r*2);
}
// Small flat text key used on the title plate's preset strip.
class PlateKey final:public juce::Button {
public:
    PlateKey(const juce::String& name,juce::Typeface::Ptr f,juce::String text):Button(name),label(std::move(text)),face(f){setWantsKeyboardFocus(false);setTitle(name);setMouseCursor(juce::MouseCursor::PointingHandCursor);}
    juce::String label;bool field=false,die=false,chevron=false;
    void paintButton(juce::Graphics& g,bool hover,bool down) override {
        // Larger hit cells surround the original 16 px painted strip.
        auto art=getLocalBounds().withY(energy::ui::presetArtTop).withHeight(energy::ui::presetArtHeight).toFloat();
        if(!field&&!chevron&&!label.equalsIgnoreCase("SAVE"))art=art.withWidth(20).withCentre(art.getCentre());
        if(label=="<")art.setX(6);
        else if(label==">")art.setX(4);
        auto b=art.reduced(.5f);
        g.setColour(juce::Colour(0xff2a0b22).withAlpha(field||chevron?.78f:(down?.7f:hover?.55f:.38f)));g.fillRoundedRectangle(b,3);
        g.setColour(pearl.withAlpha(hover||field||chevron?.35f:.18f));g.drawRoundedRectangle(b,3,.8f);
        const auto text=pearl.withAlpha(down?.75f:1.f);g.setColour(text);g.setFont(vfd::font(face,10));
        if(die)drawDie(g,juce::Rectangle<float>(9,9).withCentre(art.getCentre()),text);
        else if(chevron){
            const auto centre=art.getCentre();juce::Path path;
            path.startNewSubPath(centre.x-3,centre.y-1.5f);path.lineTo(centre.x,centre.y+1.5f);path.lineTo(centre.x+3,centre.y-1.5f);
            g.strokePath(path,juce::PathStrokeType(1.2f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        }
        else g.drawText(label,art.reduced(field?7.f:2.f,0),field?juce::Justification::centredLeft:juce::Justification::centred,true);
        vfd::ui::paintHeld(g,b,down);
        if(hasKeyboardFocus(true)){g.setColour(pink);g.drawRoundedRectangle(b,3,1.2f);}
    }
private:juce::Typeface::Ptr face;
};
juce::String modeVerb(int mode,int state) {
    if(state==4) return "STOPPED";
    if(state==3) return "RESETTING";
    if(state==1) { const char* words[]{"SPINNING","POWERING DOWN","BRAKING","STOP > START","REWINDING"}; return words[juce::jlimit(0,4,mode)]; }
    if(state==2) return mode==4?"BACK IN":"AT SPEED";
    return "READY";
}
}

// Two scrollable pages inside the existing display glass. No overlay over the hero key.
class SetupScreen final:public juce::Component {
public:
    SetupScreen(EnergyHarvesterProcessor& p,juce::Typeface::Ptr f):processor(p),face(f) {
        setName("Setup Screen");setTitle("Setup");setWantsKeyboardFocus(false);
        look.face=f;
        addKeys(engineKeys,{"CLASSIC","TRUE TAPE"},"engine",{"Classic: the original two-head pitch climb.","True Tape: continuous varispeed from the recorded audio, no grain flutter; lands with a jump back to the live signal."});
        addKeys(landingKeys,{"CLEAN","TAIL","HOLD"},"landing",{"Clean: return exactly to the dry signal at the end.","Tail: the Washout hall keeps ringing over the dry signal after the landing.","Hold: stay effected at speed until HARVEST is switched off."});
        addKeys(filterKeys,{"SMOOTH","STEEP","BAND"},"filterMode",{"12 dB low-pass sweep.","24 dB low-pass sweep.","Band-pass sweep."});
        filterKeys[0]->label="LP 12";filterKeys[1]->label="LP 24";filterKeys[2]->label="BP";
        addKeys(keepKeys,{"OFF","60 Hz","90 Hz","120 Hz","150 Hz"},"subKeep",{"Sub Keep off: the whole signal takes the effect.","Keep below 60 Hz dry.","Keep below 90 Hz dry.","Keep below 120 Hz dry.","Keep below 150 Hz dry."});
        for(size_t i=1;i<keepKeys.size();++i)keepKeys[i]->label=keepKeys[i]->label.upToFirstOccurrenceOf(" Hz",false,false);
        addKeys(gridKeys,{"OFF","1/4","BAR","2 BARS"},"gridLand",{"Grid off: TIME or SYNC sets the length.","Land on the next beat (needs a playing transport).","Land on the next bar line (needs a playing transport).","Land on the next two-bar line (needs a playing transport)."});
        addSlider(curve,"SPEED CURVE","curve","Shape of the speed change: LOG moves early, S-CURVE is the original, SLAM LATE holds back and hits at the end.",0);
        addSlider(depth,"START DEPTH","depth","How far below normal speed a start begins, in semitones (24 = quarter speed).",24);
        addSlider(resonance,"RESONANCE","resonance","Resonance of the filter sweep. 0 % keeps the original soft brightness sweep.",0);
        addSlider(start,"FILTER START","filterStart","Where the filter sweep begins (start modes) or ends (stop modes).",350);
        addSlider(mix,"MIX","mix","Parallel mix of the effected signal. 100 % is the full effect.",100);
        resonance.setTextValueSuffix(" %");mix.setTextValueSuffix(" %");
        addAndMakeVisible(latest);latest.setName("LATEST SOUND");latest.setTitle("Latest Sound");latest.label="USE LATEST SOUND";
        latest.setClickingTogglesState(false);
        latestAttachment=std::make_unique<juce::ParameterAttachment>(*p.apvts.getParameter("latestSound"),[this](float v){latest.setToggleState(v>=.5f,juce::dontSendNotification);
            latest.label=v>=.5f?"LATEST SOUND":"USE LATEST SOUND";latest.setTooltip(v>=.5f?"This project uses the 0.4.0 sound (effects recede, sub-safe effects, single-tap landing). Click to return to the exact 0.3.2 sound; the host can undo either change.":
                "This project renders exactly like ENERGY HARVESTER 0.3.2. Click to use the 0.4.0 sound: effects recede with the spin, protect the sub and land with a single tap. The host can undo it.");repaint();});
        latest.onClick=[this]{latestAttachment->setValueAsCompleteGesture(latest.getToggleState()?0.f:1.f);};
        latestAttachment->sendInitialUpdate();

    }
    ~SetupScreen() override {for(auto* s:{&curve,&depth,&resonance,&start,&mix})s->setLookAndFeel(nullptr);}
    void setPage(int p) { page=p;setSize(getWidth(),page==2?135:162);resized();repaint(); }
    void resized() override {
        // Original 22 px keys on a 27 px pitch; the audit viewport still scrolls.
        const int left=76,right=getWidth()-4;
        const auto row=[&](auto& keys,int y){
            const int width=(&keys==&engineKeys||&keys==&landingKeys||&keys==&filterKeys)?180:right-left;
            const int gap=4,w=(width-(int(keys.size())-1)*gap)/int(keys.size());
            for(size_t i=0;i<keys.size();++i){keys[i]->setBounds(left+int(i)*(w+gap),y,w,27);keys[i]->artBounds={0,0,w,22};}};
        const bool engine=page==2;
        for(auto* keys:{&engineKeys,&landingKeys,&filterKeys,&keepKeys,&gridKeys})for(auto& key:*keys)key->setVisible(engine?(keys==&engineKeys||keys==&landingKeys):(keys==&filterKeys||keys==&keepKeys||keys==&gridKeys));
        curve.setVisible(engine);depth.setVisible(engine);latest.setVisible(engine);
        resonance.setVisible(!engine);start.setVisible(!engine);mix.setVisible(!engine);
        row(engineKeys,0);row(landingKeys,27);curve.setBounds(left-6,54,right-left+6,22);depth.setBounds(left-6,81,right-left+6,22);latest.setBounds(left,108,right-left,27);latest.artBounds={0,0,right-left,22};
        row(filterKeys,0);resonance.setBounds(left-6,27,right-left+6,22);start.setBounds(left-6,54,right-left+6,22);row(keepKeys,81);row(gridKeys,108);mix.setBounds(left-6,135,right-left+6,22);
    }
    void paint(juce::Graphics& g) override {
        // This is a child of the glass viewport; no sheet, border, shadow or panel outside it.
        g.setColour(pearl.withAlpha(.72f));g.setFont(vfd::font(face,9.5f));
        const char* engineLabels[]{"ENGINE","LANDING","CURVE","DEPTH","SOUND"};
        const char* toneLabels[]{"FILTER","RES","START","SUB KEEP","GRID","MIX"};
        for(int i=0;i<(page==2?5:6);++i)g.drawText(page==2?engineLabels[i]:toneLabels[i],0,i*27,72,22,juce::Justification::centredLeft);
    }
private:
    int page=2;
    void addKeys(std::vector<std::unique_ptr<ScreenToggle>>& keys,std::initializer_list<const char*> names,const char* id,std::initializer_list<const char*> tips) {
        std::vector<ScreenToggle*> raw;auto tip=tips.begin();
        for(auto* name:names){auto k=std::make_unique<ScreenToggle>(juce::String(id).toUpperCase()+" "+name,face,false,9.f);k->label=name;
            if(tip!=tips.end())k->setTooltip(*tip++);addAndMakeVisible(*k);raw.push_back(k.get());keys.push_back(std::move(k));}
        rows.push_back(std::make_unique<ChoiceRow>(*processor.apvts.getParameter(id),raw));
    }
    void addSlider(juce::Slider& s,const char* name,const char* id,const char* tip,double reset) {
        s.setName(name);s.setTitle(name);s.setSliderStyle(juce::Slider::LinearHorizontal);s.setTextBoxStyle(juce::Slider::TextBoxRight,false,70,20);
        s.setLookAndFeel(&look);s.setTooltip(tip);s.setVelocityBasedMode(false);vfd::ui::configureSlider(s);if(auto* fine=dynamic_cast<vfd::ui::FineSlider*>(&s))fine->pixelsForFullRange=220;addAndMakeVisible(s);
        sliderAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.apvts,id,s));
        s.setDoubleClickReturnValue(true,reset);
    }
    EnergyHarvesterProcessor& processor;juce::Typeface::Ptr face;ScreenSliderLook look;
    std::vector<std::unique_ptr<ScreenToggle>> engineKeys,landingKeys,filterKeys,keepKeys,gridKeys;
    std::vector<std::unique_ptr<ChoiceRow>> rows;
    vfd::ui::FineSlider curve,depth,resonance,start,mix;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAttachments;
    ScreenToggle latest{"LATEST SOUND",face,false,10.f};std::unique_ptr<juce::ParameterAttachment> latestAttachment;
};

class HarvestCanvas final:public juce::Component,private juce::Timer {
public:
    HarvestCanvas(EnergyHarvesterProcessor& p,EnergyHarvesterEditor& e):processor(p),editor(e),
      normal(juce::Typeface::createSystemTypefaceFor(BinaryData::ChakraPetchSemiBold_ttf,BinaryData::ChakraPetchSemiBold_ttfSize)),
      italic(juce::Typeface::createSystemTypefaceFor(BinaryData::ChakraPetchBoldItalic_ttf,BinaryData::ChakraPetchBoldItalic_ttfSize)),
      harvest(italic),mode("Time / Sync",normal,true),info(theme(),normal),overlay("ENERGY HARVESTER",theme(),BinaryData::VfdLogo_svg,BinaryData::VfdLogo_svgSize,normal),setup(p,normal),menuLook(std::make_shared<vfd::ui::MenuLookAndFeel>(glass,juce::Colour(0xffc3ff62),normal)),tooltips(*menuLook) {
        setOpaque(true);shellSource=juce::ImageCache::getFromMemory(BinaryData::DeviceShellfullbleed_png,BinaryData::DeviceShellfullbleed_pngSize);
        look.face=normal;addAndMakeVisible(harvest);harvest.setBounds(160,210,240,240);harvest.setExplicitFocusOrder(6);
        buttonAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts,"harvest",harvest);
        configureSlider(time,"SPIN-UP TIME",8);configureSlider(division,"SPIN-UP DIVISION",8);configureSlider(fx,"FX AMOUNT",9);
        const char* names[]{"PANNING","CHORUS","PHASER","FLANGER","WASHOUT"};const char* ids[]{"fxPan","fxChorus","fxPhaser","fxFlanger","fxWashout"};
        for(int i=0;i<5;++i){auto b=std::make_unique<ScreenToggle>(names[i],normal);b->setBounds(energy::ui::screenKeyBounds(i));b->setExplicitFocusOrder(i+1);b->setTooltip(juce::String("Include ")+names[i]+" in the spin. FX Amount controls every selected effect.");addAndMakeVisible(*b);effectAttachments[size_t(i)]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts,ids[i],*b);effectButtons[size_t(i)]=std::move(b);}
        // MODE page: the five gestures as display keys.
        const char* modeLabels[]{"START","STOP","BRAKE","STOP>START","REWIND"};
        const char* modeTips[]{"Tape Start: rise from below speed to the original pitch.","Tape Stop: power down to silence; stays silent while HARVEST is on.",
            "Brake: a turntable brake with constant deceleration to a stop.","Stop > Start: stop over the first half, restart over the second.","Rewind: brake, spin backwards and snap back at the end."};
        std::vector<ScreenToggle*> modeRaw;
        for(int i=0;i<5;++i){auto b=std::make_unique<ScreenToggle>(juce::String("MODE ")+modeLabels[i],normal);b->label=modeLabels[i];b->setBounds(energy::ui::screenKeyBounds(i));
            b->setTooltip(modeTips[i]);addChildComponent(*b);modeRaw.push_back(b.get());modeButtons[size_t(i)]=std::move(b);}
        modeRow=std::make_unique<ChoiceRow>(*p.apvts.getParameter("mode"),modeRaw);
        // Four audit pages in the original small glass-tab style.
        const char* tabNames[]{"FX","MODE","ENGINE","TONE"};
        const char* tabTips[]{"Show effects.","Choose the tape gesture.","SETUP: engine, landing, curve, depth and SOUND. Scroll the screen for more.","SETUP: filter, resonance, start, SUB SAFE, grid and mix. Scroll the screen for more."};
        for(int i=0;i<4;++i){auto t=std::make_unique<ScreenToggle>(juce::String("PAGE ")+tabNames[i],normal,false,8.5f);t->label=tabNames[i];t->setClickingTogglesState(false);
            t->setBounds(energy::ui::tabHitBounds(i));t->artBounds=energy::ui::tabArtBounds;t->setTooltip(tabTips[i]);t->onClick=[this,i]{showPage(i);};addAndMakeVisible(*t);tabs[size_t(i)]=std::move(t);}
        showPage(0);
        addAndMakeVisible(mode);mode.setBounds(78,491,84,27);mode.artBounds={0,3,79,21};mode.setExplicitFocusOrder(7);mode.setTooltip("Switch between milliseconds and tempo-synced note or bar lengths. Timing changes apply to the next launch.");
        modeAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts,"syncMode",mode);mode.onClick=[this]{updateMode();};
        time.setBounds(168,474,320,42);division.setBounds(time.getBounds());fx.setBounds(168,529,320,42);
        timeAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts,"spinUpMs",time);
        divisionAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts,"syncDivision",division);
        fxAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts,"fxAmount",fx);
        time.textFromValueFunction=[](double v){return v<1000?juce::String(int(std::round(v)))+" ms":juce::String(v*.001,2)+" s";};
        time.valueFromTextFunction=[](const juce::String& t){auto v=t.getDoubleValue();return t.trim().endsWithIgnoreCase("ms")?v:t.trim().endsWithIgnoreCase("s")?v*1000:v;};
        fx.textFromValueFunction=[](double v){return juce::String(v, std::abs(v-std::round(v))<.001?0:1)+"%";};
        division.textFromValueFunction=[](double v){return juce::String(energy::divisions[juce::jlimit(0,5,int(std::round(v)))]);};
        division.valueFromTextFunction=[this](const juce::String& text){for(int i=0;i<6;++i)if(text.trim().equalsIgnoreCase(energy::divisions[i]))return double(i);return division.getValue();};
        division.setDoubleClickReturnValue(true,1);division.setTooltip("Tempo-synced length: 1/8, 1/4, 1/2, 1 bar, 2 bars or 4 bars, from the host tempo and time signature at the launch. Land On Grid overrides it.");
        time.updateText();division.updateText();fx.updateText();updateMode();
        time.setDoubleClickReturnValue(true,800);fx.setDoubleClickReturnValue(true,45);
        time.setTooltip("Length of the gesture. Changes while spinning apply to the next launch. Land On Grid overrides it.");
        fx.setTooltip("Intensity of every selected screen effect. Zero keeps the basic tape gesture.");
        outputLook.face=normal;addAndMakeVisible(output);output.setName("OUTPUT");output.setTitle("Output Level");
        output.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);output.setTextBoxStyle(juce::Slider::TextBoxBelow,false,80,22);
        output.setLookAndFeel(&outputLook);output.setBounds(115,598,88,90);output.setWantsKeyboardFocus(false);output.setExplicitFocusOrder(10);
        output.setRotaryParameters(juce::MathConstants<float>::pi*1.25f,juce::MathConstants<float>::pi*2.75f,true);
        output.setMouseDragSensitivity(220);output.setVelocityBasedMode(false);output.setVelocityModeParameters(1,1,0,false);
        outputAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts,"outputDb",output);
        output.textFromValueFunction=[](double value){return (value>0?juce::String("+"):juce::String())+juce::String(value,1)+" dB";};
        output.valueFromTextFunction=[](const juce::String& text){return text.getDoubleValue();};output.updateText();output.setDoubleClickReturnValue(true,0);
        output.setTooltip("Level of the effected voice. Clean audio keeps its original level. Shift-drag for fine adjustment; click the value to type dB. Double-click restores 0 dB.");
        // Preset strip restored to the title plate; all audit controls remain.
        for(auto* k:{&previous,&presetField,&dropdown,&next,&dice,&save})addAndMakeVisible(*k);
        presetField.field=true;presetField.setTooltip("Choose a factory or user preset.");previous.setTooltip("Previous preset");next.setTooltip("Next preset");
        dice.die=true;dice.setTooltip(vfd::ui::words::shuffle);
        save.setTooltip("Save a user preset. Choose Replace or Save a copy if the name is in use.");
        const auto row=energy::ui::presetRowLayout(energy::ui::presetPlate);jassert(row.fits);
        presetField.setBounds(row.name);dropdown.setBounds(row.dropdown);dice.setBounds(row.shuffle);previous.setBounds(row.previous);next.setBounds(row.next);save.setBounds(row.save);
        dropdown.field=true;dropdown.chevron=true;
        previous.onClick=[this]{stepPreset(-1);};next.onClick=[this]{stepPreset(1);};presetField.onClick=[this]{queuePresetMenu();};dropdown.onClick=presetField.onClick;vfd::ui::openMenuOnPress(presetField);vfd::ui::openMenuOnPress(dropdown);save.onClick=[this]{savePreset();};
        dice.onClick=[this]{randomPreset();};
        updatePresetLabel();
        addAndMakeVisible(info);info.setBounds(228,615,104,40);info.setExplicitFocusOrder(11);
        info.paintKey=[this](juce::Graphics& g,juce::Rectangle<float> bounds,bool over,bool down){paintInfoKey(g,bounds,over,down,normal);};
        addChildComponent(setupViewport);setupViewport.setViewedComponent(&setup,false);setupViewport.setScrollBarsShown(true,false);setupViewport.setScrollBarThickness(energy::ui::setupScrollBarThickness);
        setupViewport.setBounds(energy::ui::setupViewBounds);setupViewport.getVerticalScrollBar().setSingleStepSize(27);
        setupViewport.getVerticalScrollBar().setColour(juce::ScrollBar::thumbColourId,pink);
        setup.setSize(energy::ui::setupContentWidth,135);
        overlay.scrollViewport().getVerticalScrollBar().setColour(juce::ScrollBar::thumbColourId,pink);
        info.onClick=[this]{idle.userInput(vfd::ui::monotonicMs());overlay.open(&info);overlay.scrollViewport().setViewPosition(0,0);};editor.addChildComponent(overlay);overlay.setBounds(editor.getLocalBounds());
        addMouseListener(this,true);
        lastTime=juce::Time::getMillisecondCounterHiRes()*.001;startTimer(33);
        setSize(560,720);
    }
    ~HarvestCanvas() override {if(saveWindow)saveWindow->exitModalState(0);setupViewport.setViewedComponent(nullptr,false);removeMouseListener(this);time.setLookAndFeel(nullptr);division.setLookAndFeel(nullptr);fx.setLookAndFeel(nullptr);output.setLookAndFeel(nullptr);}
    void configureSlider(juce::Slider& s,const char* name,int order) {
        s.setName(name);s.setTitle(name);s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setTextBoxStyle(juce::Slider::TextBoxRight,false,74,30);s.setLookAndFeel(&look);
        vfd::ui::configureSlider(s);s.setExplicitFocusOrder(order);s.setVelocityBasedMode(false);
        if(auto* fine=dynamic_cast<vfd::ui::FineSlider*>(&s))fine->pixelsForFullRange=220;
        addAndMakeVisible(s);
    }
    // Deterministic frame for tests and screenshots: settle the lights for the current processor state, then
    // run `seconds` of motion at 60 fps with a steady programme level.
    void preview(double seconds) {
        lights.reset();auto in=inputs(false);in.active=true;in.level=.35f;
        for(int i=0,n=36+int(std::round(seconds*60));i<n;++i)lights.advance(1./60,in);
        updatePresetLabel();repaint();
    }
    void step(double seconds){lights.advance(seconds,inputs(true));updatePresetLabel();repaint();}
    double measureAnimationPaint(){juce::Image probe(juce::Image::ARGB,560,720,true);juce::Graphics g(probe);const double start=juce::Time::getMillisecondCounterHiRes();
        drawLights(g);lights.paintRing(g,processor.visualProgress);return juce::Time::getMillisecondCounterHiRes()-start;}
    void showPage(int page){
        page=juce::jlimit(0,3,page);idle.userInput(vfd::ui::monotonicMs());
        for(auto& b:effectButtons)b->setVisible(page==0);for(auto& b:modeButtons)b->setVisible(page==1);
        for(int i=0;i<4;++i)tabs[size_t(i)]->setToggleState(i==page,juce::dontSendNotification);
        setupViewport.setVisible(page>=2);setup.setPage(page);setupViewport.setViewPosition(0,0);currentPage=page;repaint(94,88,372,110);
    }
    void mouseDown(const juce::MouseEvent& event) override {
        idle.userInput(vfd::ui::monotonicMs());
        if(event.originalComponent!=this||!event.mods.isPopupMenu())return;
        juce::PopupMenu m;m.setLookAndFeel(menuLook.get());m.addItem(1,"Reduced Motion",true,processor.reducedMotion.load());m.addSeparator();
        vfd::ui::addSizeMenuItems(m,{viewWidth,viewHeight},availableArea(),processor.uiScale);
        m.showMenuAsync(vfd::ui::menuOptions(*this).withMousePosition(),[safe=juce::Component::SafePointer<HarvestCanvas>(this),keepLook=menuLook](int choice){
            if(!safe)return;if(choice==1)safe->processor.reducedMotion=!safe->processor.reducedMotion.load();
            if(choice==1000)choice=vfd::ui::largestFittingSize({viewWidth,viewHeight},safe->availableArea());
            if(std::find(EnergyHarvesterProcessor::uiScales.begin(),EnergyHarvesterProcessor::uiScales.end(),choice)!=EnergyHarvesterProcessor::uiScales.end()){
                safe->processor.uiScale=choice;safe->editor.setSize(viewWidth*choice/100,viewHeight*choice/100);}
            if(choice!=0)safe->processor.updateHostDisplay(juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
        });
    }
    static bool fits(int scale,juce::Rectangle<int> area){return area.isEmpty()||vfd::ui::sizeFits({viewWidth,viewHeight},scale/100.f,area);}
    juce::Rectangle<int> availableArea() const {
        const auto& displays=juce::Desktop::getInstance().getDisplays();
        if(isShowing())if(auto* d=displays.getDisplayForRect(getScreenBounds()))return d->userBounds.toNearestInt();
        if(auto* d=displays.getPrimaryDisplay())return d->userBounds.toNearestInt();
        return {};
    }
    void paint(juce::Graphics& g) override {
        paintShell(g);
        g.setColour(juce::Colour(0xff16021a).withAlpha(.22f*(1-lights.charge())));g.fillRect(viewport);
        drawLights(g);
        g.setColour(pearl);g.setFont(vfd::font(italic,25));g.drawText("ENERGY HARVESTER",161,26,290,27,juce::Justification::centredLeft);
        for(int i=0;i<3;++i){const float x=126.f+i*9;juce::Path p;p.startNewSubPath(x,28);p.lineTo(x+6,28);p.lineTo(x-4,49);p.lineTo(x-10,49);p.closeSubPath();g.fillPath(p);}
        const auto shown=inputs(false);const int state=shown.state;const bool bypass=shown.bypassed;
        const int modeIndex=juce::roundToInt(processor.apvts.getRawParameterValue("mode")->load());
        const int voiceMode=state==0?modeIndex:processor.visualMode.load();
        const juce::String status=bypass?"BYPASSED":!shown.active&&shown.gate?"STANDBY":modeVerb(voiceMode,state);
        if(currentPage<2){
        g.setColour(pearl);g.setFont(vfd::font(italic,21));g.drawText(status,energy::ui::statusBounds,juce::Justification::centredLeft);
        g.setFont(vfd::font(normal,10));
        const bool sync=mode.getToggleState();const auto raw=[this](const char* id){return processor.apvts.getRawParameterValue(id)->load();};
        const char* modeNames[]{"TAPE START","TAPE STOP","BRAKE","STOP > START","REWIND"};
        juce::String sub=modeNames[juce::jlimit(0,4,modeIndex)];
        const int grid=juce::roundToInt(raw("gridLand"));
        if(state==2&&!bypass)sub=juce::roundToInt(raw("landing"))==2?"HOLDING AT SPEED":juce::roundToInt(raw("landing"))==1?"CLEAN AUDIO + TAIL":"CLEAN AUDIO";
        else if(state==4)sub="SILENT UNTIL HARVEST IS OFF";
        else if(bypass)sub="CLEAN AUDIO";
        else if(grid>0){const char* g2[]{"","BEAT","BAR","2 BARS"};sub+=" / LANDS ON THE NEXT "+juce::String(g2[grid]);}
        else if(sync)sub+=" / "+juce::String(processor.hostBpm.load(),1)+" BPM"+(processor.hasHostTempo.load()?" SYNC":" FALLBACK");
        if(!shown.active&&shown.gate)sub="WAITING FOR AUDIO";
        else if(raw("latestSound")<.5f)sub+=" / ORIGINAL";
        g.setFont(vfd::font(normal,10));g.drawText(sub,energy::ui::captionBounds,juce::Justification::centredLeft,true);
        const float progress=shown.progress;
        g.setColour(pink.withAlpha(.23f));g.fillRect(121.f,145.f,314.f,1.5f);g.setColour(pearl);g.fillRect(121.f,145.f,314.f*progress,1.5f);
        }else{
            g.setColour(pearl);g.setFont(vfd::font(normal,13));
            g.drawText(currentPage==2?"ENGINE":"TONE",110,101,150,22,juce::Justification::centredLeft);
        }
        lights.paintRing(g,shown.progress);
        g.setFont(vfd::font(normal,11.f));
        g.setColour(juce::Colour(0xff260a1b));g.drawText("OUTPUT",115,586,88,16,juce::Justification::centred);
        g.setColour(pearl);g.drawText("OUTPUT",115,585,88,16,juce::Justification::centred);
        g.setFont(vfd::font(normal,12.f));g.setColour(ink);g.drawText(modeIndex==0?"SPIN-UP":"LENGTH",80,473,90,20,juce::Justification::centredLeft);
        g.setFont(vfd::font(normal,14.5f));g.drawText("FX AMOUNT",80,536,90,27,juce::Justification::centredLeft);
    }
private:
    void updateMode(){const bool sync=mode.getToggleState();time.setVisible(!sync);division.setVisible(sync);repaint();}
    // Preset strip -----------------------------------------------------------------------------------------
    std::vector<energy::presets::Preset> allPresets() const {
        auto list=energy::presets::factory();
        for(auto& p:energy::presets::userPresets(energy::presets::userRoot()))list.push_back(p);
        return list;
    }
    void updatePresetLabel(){
        const auto [folder,name]=processor.presetLabel();
        const auto values=processor.currentValues();
        if(signatureFolder!=folder||signatureName!=name){
            signatureFolder=folder;signatureName=name;referenceValues=values;
            for(const auto& candidate:allPresets())if(candidate.folder==folder&&candidate.name==name){
                for(const auto& [id,value]:candidate.values)if(auto* parameter=processor.apvts.getParameter(id)){
                    const auto normalized=parameter->convertTo0to1(parameter->getNormalisableRange().snapToLegalValue(value));referenceValues[id]=parameter->convertFrom0to1(normalized);}
                break;
            }
        }
        bool dirty=false;for(const auto& [id,value]:referenceValues)if(id!="harvest"&&id!="latestSound"&&std::abs(values.at(id)-value)>0.f)dirty=true;
        const juce::String markedName=name+(dirty?" *":"");
        const juce::String text=folder.isEmpty()?markedName:folder+" / "+markedName;
        if(text!=presetField.label){presetField.label=text;presetField.setTitle("Preset: "+folder+" / "+markedName);presetField.repaint();}
        presetField.setTooltip(vfd::ui::presetTooltip(name,folder));dropdown.setTooltip(presetField.getTooltip());

    }
    void load(const energy::presets::Preset& p){processor.applyPreset(p.values,p.folder,p.name);referenceValues=processor.currentValues();signatureFolder=p.folder;signatureName=p.name;idle.userInput(vfd::ui::monotonicMs());updatePresetLabel();updateMode();repaint();}
    void stepPreset(int direction){
        const auto list=allPresets();if(list.empty())return;
        const auto [folder,name]=processor.presetLabel();int index=-1;
        for(size_t i=0;i<list.size();++i)if(list[i].folder==folder&&list[i].name==name)index=int(i);
        index=index<0?(direction>0?0:int(list.size())-1):(index+direction+int(list.size()))%int(list.size());
        load(list[size_t(index)]);
    }
    // A stored preset, not new settings: any factory or user preset the browser lists except the loaded one.
    void randomPreset(){
        const auto list=allPresets();const auto [folder,name]=processor.presetLabel();
        if(const auto index=energy::presets::randomPick(list,folder,name,juce::Random::getSystemRandom()))load(list[*index]);
    }
    void queuePresetMenu(){juce::MessageManager::callAsync([safe=juce::Component::SafePointer<HarvestCanvas>(this)]{if(safe)safe->showPresetMenu();});}
    void showPresetMenu(){
        menuPresets=allPresets();juce::PopupMenu menu,user;menu.setLookAndFeel(menuLook.get());std::map<juce::String,juce::PopupMenu> folders,userFolders;juce::StringArray order,userOrder;
        const auto [currentFolder,currentName]=processor.presetLabel();
        for(size_t i=0;i<menuPresets.size();++i){const auto& p=menuPresets[i];auto& target=p.factory?folders[p.folder]:userFolders[p.folder];
            (p.factory?order:userOrder).addIfNotAlreadyThere(p.folder);target.addItem(int(i)+1,p.name,true,p.folder==currentFolder&&p.name==currentName);}
        menu.addSectionHeader("FACTORY");for(auto& f:order)menu.addSubMenu(f,folders[f]);
        if(userOrder.isEmpty())user.addItem(-3,"No saved presets yet",false);
        // Preserve folders as native flyouts, including nested imported folders.
        std::function<void(juce::PopupMenu&,juce::String)> append=[&](juce::PopupMenu& target,juce::String prefix){
            juce::StringArray children;
            for(const auto& f:userOrder)if(f.startsWith(prefix)){auto rest=f.substring(prefix.length());auto first=rest.upToFirstOccurrenceOf("/",false,false);children.addIfNotAlreadyThere(first);}
            for(const auto& part:children){const auto path=prefix+part;juce::PopupMenu sub;if(userFolders.count(path))sub=userFolders[path];append(sub,path+"/");target.addSubMenu(part,sub);}
        };
        append(user,{});menu.addSeparator();menu.addSubMenu("USER",user);
        menu.addSeparator();menu.addItem(-1,"Save preset...");menu.addItem(-2,"Show User Presets Folder");
        menu.showMenuAsync(vfd::ui::menuOptions(presetField),[safe=juce::Component::SafePointer<HarvestCanvas>(this),keepLook=menuLook](int choice){
            if(!safe)return;
            if(choice>0&&size_t(choice)<=safe->menuPresets.size())safe->load(safe->menuPresets[size_t(choice-1)]);
            if(choice==-1)safe->savePreset();
            if(choice==-2)vfd::ui::revealPresetFolder(energy::presets::userRoot());
        });
    }
    void savePreset(){
        if(saveWindow){saveWindow->toFront(true);return;}
        const auto [folder,name]=processor.presetLabel();
        const juce::Component::SafePointer<HarvestCanvas> safe(this);
        auto content=std::make_unique<energy::ui::PresetSaveContent>(energy::presets::saveBackend(energy::presets::userRoot(),"My Presets",processor.currentValues()),name=="Default"||name=="Project"?"My Preset":name,normal);
        auto* body=&content->panel;body->nameEditor().setInputRestrictions(60);
        body->setFolderField(folder.isNotEmpty()&&folder!="Unfiled"?folder:juce::String("My Presets"),[safe](const juce::String& selected){
            if(!safe)return vfd::ui::SaveBackend{[](const std::string&){return false;},[](const std::string&,bool){return vfd::ui::WriteResult{false,"The editor closed."};}};
            return energy::presets::saveBackend(energy::presets::userRoot(),selected,safe->processor.currentValues());
        });
        content->setScale(float(editor.getWidth())/viewWidth);
        juce::DialogWindow::LaunchOptions options;options.dialogTitle="Save preset";options.dialogBackgroundColour=juce::Colour(0xff280a22);options.useNativeTitleBar=true;options.resizable=false;options.escapeKeyTriggersCloseButton=true;options.content.setOwned(content.release());
        saveWindow=options.launchAsync();const auto window=saveWindow;
        body->onCancel=[window]{if(window)window->exitModalState(0);};
        juce::Component::SafePointer<vfd::ui::PresetSavePanel> safeBody(body);
        body->onSaved=[safe,window,safeBody](const juce::String& actual){
            if(safe&&safeBody){const auto selected=energy::presets::cleanName(safeBody->folderEditor().getText());
                safe->processor.setPresetLabel(selected,energy::presets::cleanName(actual));safe->referenceValues=safe->processor.currentValues();safe->signatureFolder=selected;safe->signatureName=energy::presets::cleanName(actual);
                safe->processor.updateHostDisplay(juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));safe->updatePresetLabel();}
            if(window)window->exitModalState(1);
        };
    }
    void paintShell(juce::Graphics& g) {
        // Resample the full-resolution shell once per screen density and zoom, then blit it: sharp on Retina
        // and at 125%, and cheap at 60 fps.
        const float scale=g.getInternalContext().getPhysicalPixelScaleFactor();
        const int w=juce::jmax(1,juce::roundToInt(560*scale)),h=juce::jmax(1,juce::roundToInt(720*scale));
        if(shellCache.getWidth()!=w||shellCache.getHeight()!=h){
            shellCache=juce::Image(juce::Image::RGB,w,h,false);juce::Graphics cache(shellCache);
            cache.setImageResamplingQuality(juce::Graphics::highResamplingQuality);cache.drawImage(shellSource,juce::Rectangle<float>(0,0,float(w),float(h)));
        }
        g.drawImage(shellCache,juce::Rectangle<float>(0,0,560,720));
    }
    void drawLights(juce::Graphics& g) {
        // Board light lives in the PCB under the resin: clip away the socket and the glass and resin panels.
        juce::Graphics::ScopedSaveState state(g);
        juce::Path board;board.setUsingNonZeroWinding(false);board.addRectangle(viewport);
        const float r=energy::ui::HarvestLights::lipRadius+2;
        board.addEllipse(energy::ui::HarvestLights::centreX-r,energy::ui::HarvestLights::centreY-r,r*2,r*2);
        g.reduceClipRegion(board);
        for(auto rect:{juce::Rectangle<int>(108,25,359,51),{94,88,372,110},{63,459,433,124},{218,606,125,57},{111,583,96,106}})g.excludeClipRegion(rect);
        lights.paintBoard(g);
    }
    energy::ui::LightInputs inputs(bool consumeLevel) {
        energy::ui::LightInputs in;
        in.gate=processor.visualGate;in.state=processor.visualState;in.progress=processor.visualProgress;in.ratio=processor.visualRatio;
        in.bypassed=processor.visualBypass;in.reducedMotion=processor.reducedMotion;in.dimmed=overlay.isVisible();
        if(consumeLevel)in.level=processor.visualLevel.exchange(0.f,std::memory_order_relaxed);
        // When the host isn't running audio, nothing is published: follow the HARVEST switch itself so the
        // screen and lights still answer the click.
        const auto now=vfd::ui::monotonicMs(),stamp=processor.audioActivity.seen.load(std::memory_order_relaxed);
        // EH-2 is stricter than transport-only markers: tape light travels only with real signal.
        in.active=stamp!=0&&now>=stamp-1&&now-(stamp-1)<vfd::ui::markerSilenceMs;
        if(!in.active){in.gate=processor.apvts.getRawParameterValue("harvest")->load()>=.5f;in.progress=lastMeaningfulProgress;in.state=0;}
        else lastMeaningfulProgress=in.progress;
        return in;
    }
    void timerCallback() override {
        if(division.isVisible()!=mode.getToggleState())updateMode();
        const auto now=juce::Time::getMillisecondCounterHiRes()*.001;const double dt=std::min(.1,now-lastTime);lastTime=now;
        const bool visible=isShowing()||getPeer()==nullptr;
        const int poll=idle.pollIntervalMs(visible);if(getTimerInterval()!=poll)startTimer(poll);
        if(!visible)return;
        updatePresetLabel();
        const auto in=inputs(true);
        const auto previousLights=lights.displayState();
        const float previousCharge=lights.charge();
        bool parametersChanged=false;
        for(int i=0;i<EnergyHarvesterProcessor::parameterCount;++i){const float value=processor.apvts.getRawParameterValue(EnergyHarvesterProcessor::parameterId(i))->load();
            if(std::abs(value-displayParameters[size_t(i)])>0.f){parametersChanged=true;displayParameters[size_t(i)]=value;}}
        if(parametersChanged)idle.userInput(vfd::ui::monotonicMs());
        lights.advance(dt,in);
        const bool animated=lights.displayState()!=previousLights&&idle.awake(processor.audioActivity,vfd::ui::monotonicMs());

        const int modeNow=juce::roundToInt(processor.apvts.getRawParameterValue("mode")->load());
        const bool changed=in.state!=lastState||std::abs(in.progress-lastProgress)>.00001f||in.reducedMotion!=lastReduced
            ||in.bypassed!=lastBypassed||in.gate!=lastGate||in.active!=lastActive||parametersChanged||modeNow!=lastMode;
        // The original charge-dependent tint covers the entire shell, including title and footer.
        if(std::abs(lights.charge()-previousCharge)>0.f)repaint(viewport.toNearestInt());
        else if(animated)repaint(21,80,518,500);
        if(changed)repaint(94,88,372,110);
        lastActive=in.active;lastState=in.state;lastProgress=in.progress;lastReduced=in.reducedMotion;lastBypassed=in.bypassed;lastGate=in.gate;lastMode=modeNow;
    }
    EnergyHarvesterProcessor& processor;EnergyHarvesterEditor& editor;
    juce::Typeface::Ptr normal,italic;juce::Image shellSource,shellCache;FaderLook look;OutputLook outputLook;
    HarvestButton harvest;ScreenToggle mode;vfd::ui::FineSlider time,division,fx;OutputSlider output;
    std::array<std::unique_ptr<ScreenToggle>,5> effectButtons,modeButtons;std::array<std::unique_ptr<ScreenToggle>,4> tabs;std::unique_ptr<ChoiceRow> modeRow;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>,5> effectAttachments;vfd::InfoButton info;vfd::InfoOverlay overlay;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> buttonAttachment,modeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> timeAttachment,divisionAttachment,fxAttachment,outputAttachment;
    PlateKey previous{"PREVIOUS PRESET",normal,"<"},presetField{"PRESET",normal,"Default"},dropdown{"PRESET MENU",normal,{}},next{"NEXT PRESET",normal,">"},dice{"RANDOM PRESET",normal,{}},save{"SAVE PRESET",normal,"SAVE"};
    juce::Viewport setupViewport;SetupScreen setup;juce::Component::SafePointer<juce::DialogWindow> saveWindow;std::vector<energy::presets::Preset> menuPresets;
    energy::ui::HarvestLights lights;std::shared_ptr<vfd::ui::MenuLookAndFeel> menuLook;vfd::ui::Tooltips tooltips;vfd::ui::IdlePolicy idle;
    std::array<float,EnergyHarvesterProcessor::parameterCount> displayParameters{};
    std::map<juce::String,float> referenceValues;juce::String signatureFolder,signatureName;float lastMeaningfulProgress=0;
    double lastTime=0;
    int lastState=-1,lastMode=-1,currentPage=0;float lastProgress=-1;bool lastActive=false,lastReduced=false,lastBypassed=false,lastGate=false;
    friend class EnergyHarvesterEditor;
};
EnergyHarvesterEditor::EnergyHarvesterEditor(EnergyHarvesterProcessor& p):AudioProcessorEditor(p),canvas(std::make_unique<HarvestCanvas>(p,*this)) {
    setOpaque(true);addAndMakeVisible(*canvas);setResizable(true,false);
    setResizeLimits(viewWidth*90/100,viewHeight*90/100,viewWidth*150/100,viewHeight*150/100);
    if(auto* c=getConstrainer())c->setFixedAspectRatio(double(viewWidth)/viewHeight);
    // Open at the saved size, or the largest size that fits this display.
    int scale=p.uiScale;const auto area=canvas->availableArea();
    if(!area.isEmpty()&&!HarvestCanvas::fits(scale,area)){const int fit=vfd::ui::largestFittingSize({viewWidth,viewHeight},area);if(fit>0)scale=fit;}
    setSize(viewWidth*scale/100,viewHeight*scale/100);
    restoringSize=false;
    hostKeys.apply();
}
EnergyHarvesterEditor::~EnergyHarvesterEditor()=default;
void EnergyHarvesterEditor::resized(){if(canvas){canvas->setBounds(0,0,560,720);
    canvas->setTransform(juce::AffineTransform::translation(-viewport.getX(),-viewport.getY()).scaled(float(getWidth())/viewWidth));
    canvas->overlay.setEditorBounds(getLocalBounds(), {viewWidth,viewHeight});
    if(canvas->saveWindow)if(auto* content=dynamic_cast<energy::ui::PresetSaveContent*>(canvas->saveWindow->getContentComponent()))
        content->setScale(float(getWidth())/viewWidth);
    if(!restoringSize){
        const double scale=100.0*getWidth()/viewWidth;
        const auto& scales=EnergyHarvesterProcessor::uiScales;
        const int nearest=*std::min_element(scales.begin(),scales.end(),[scale](int a,int b){return std::abs(a-scale)<std::abs(b-scale);});
        if(canvas->processor.uiScale.exchange(nearest)!=nearest)
            canvas->processor.updateHostDisplay(juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
    }
}}
void EnergyHarvesterEditor::stepPreset(int direction){canvas->stepPreset(direction);}
void EnergyHarvesterEditor::previewTime(double t){canvas->preview(t);}
void EnergyHarvesterEditor::stepAnimationForTesting(double seconds){canvas->step(seconds);}
double EnergyHarvesterEditor::measureAnimationPaint(){return canvas->measureAnimationPaint();}
void EnergyHarvesterEditor::showPageForTesting(int page){canvas->showPage(page);}

juce::LookAndFeel& EnergyHarvesterEditor::menuLookForTesting(){return *canvas->menuLook;}
void EnergyHarvesterEditor::scrollSetupForTesting(bool bottom){canvas->setupViewport.setViewPosition(0,bottom?10000:0);}
