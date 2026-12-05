// Claude only, outside sandbox. Direct JUCE actions never move the real mouse pointer.
#include "SuiteGuiTests.h"
#include "Plugin/YoiBoiProcessor.h"
#include "VfdUiKit.h"
#include "VfdInfo.h"
#include "UI/SuiteUiPolicy.h"
#include <iostream>
namespace yoiboi {
namespace {
template<class T> T* control(juce::Component& root, const juce::String& name) {
    if(auto* c=dynamic_cast<T*>(&root)) if(c->getTitle()==name || c->getName()==name) return c;
    for(auto* child:root.getChildren()) if(auto* c=control<T>(*child,name))return c; return nullptr;
}
void pump(int ms=80) {
    const auto end=juce::Time::getMillisecondCounterHiRes()+ms;
    do { juce::Timer::callPendingTimersSynchronously(); juce::MessageManager::getInstance()->runDispatchLoopUntil(5); }
    while(juce::Time::getMillisecondCounterHiRes()<end);
}
bool click(juce::Component& root, const juce::String& name) {
    auto* b=control<juce::Button>(root,name); if(!b || !b->isEnabled() || !b->onClick)return false;
    const juce::Component::SafePointer<juce::Component> safeRoot(&root);
    // A callback can dismiss its own window. Keep the callable alive, and never
    // touch the opener after running it or dispatching pending messages.
    const auto action=b->onClick; action(); pump(); return safeRoot!=nullptr;
}
struct NativeMenuObservation {
    bool present=false, floating=false;
    float fontHeight=0;
};
NativeMenuObservation observeNativeMenu(juce::Button& opener) {
    NativeMenuObservation observed;
    if (!opener.onClick) return observed;
    const auto action=opener.onClick; action();
    const auto deadline=juce::Time::getMillisecondCounterHiRes()+150;
    do {
        if (auto* menu=juce::Component::getCurrentlyModalComponent()) {
            observed.present=true;
            observed.floating=menu->isOnDesktop() && menu->getParentComponent()==nullptr
                && menu->getPeer()!=opener.getPeer();
            observed.fontHeight=menu->getLookAndFeel().getPopupMenuFont().getHeight();
            break;
        }
        // Preset openers post callAsync. Inspect immediately after it runs,
        // before the stock menu's background-process dismissal timer fires.
        // In particular, do not use click()'s normal 80 ms/timer pump here.
        juce::MessageManager::getInstance()->runDispatchLoopUntil(1);
    } while (juce::Time::getMillisecondCounterHiRes()<deadline);
    juce::PopupMenu::dismissAllActiveMenus(); pump(1);
    return observed;
}
juce::Image render(juce::Component& component) {
    if(component.getWidth()<=0 || component.getHeight()<=0)return {};
    juce::Image image(juce::Image::ARGB,component.getWidth(),component.getHeight(),true);
    juce::Graphics g(image); component.paintEntireComponent(g,true); return image;
}
std::uint64_t hash(const juce::Image& image) {
    std::uint64_t h=1469598103934665603ULL;
    for(int y=0;y<image.getHeight();++y) for(int x=0;x<image.getWidth();++x) { h^=image.getPixelAt(x,y).getARGB(); h*=1099511628211ULL; } return h;
}
bool write(const juce::Image& image,const juce::File& path) {
    if(image.isNull())return false;
    auto out=path.createOutputStream(); if(!out || !out->setPosition(0) || out->truncate().failed())return false;
    return juce::PNGImageFormat().writeImageToStream(image,*out);
}
bool corners(const juce::Image& image) {
    if(image.isNull() || image.getWidth()<18 || image.getHeight()<18)return false;
    for(auto p:{juce::Point<int>(0,0),{image.getWidth()-1,0},{0,image.getHeight()-1},{image.getWidth()-1,image.getHeight()-1}}) {
        const auto rim=image.getPixelAt(p.x,p.y); if(rim.isOpaque() && rim.getBrightness()<.04f)return false;
        const auto inside=image.getPixelAt(p.x<10?8:image.getWidth()-9,p.y<10?8:image.getHeight()-9);
        if(inside.getAlpha()<240 || inside.getBrightness()<.04f)return false;
    } return true;
}
struct TemporaryUi {
    juce::File root=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("YOI-BOI-UI-audit-"+juce::Uuid().toString());
    ~TemporaryUi(){root.deleteRecursively();}
};
struct EditorPeer {
    juce::Component holder;
    explicit EditorPeer(juce::Component& editor) {
        holder.setSize(editor.getWidth(), editor.getHeight()); holder.addAndMakeVisible(editor);
        holder.setTopLeftPosition(-6000,-6000); holder.addToDesktop(juce::ComponentPeer::windowIsTemporary); holder.setVisible(true); pump();
    }
    ~EditorPeer() {holder.removeFromDesktop();holder.removeAllChildren();}
    bool isOpen()const{return holder.getPeer()!=nullptr;}
};
// LaunchOptions owns/deletes modal windows asynchronously. Dismiss and drain a
// test's save dialog while its editor, processor and temporary folder still live.
struct ModalCleanup {
    juce::Component::SafePointer<juce::DialogWindow> window;
    ~ModalCleanup(){juce::PopupMenu::dismissAllActiveMenus();if(window)window->exitModalState(0);pump();}
};
juce::MouseEvent event(juce::Component& c,juce::Point<float> p,juce::ModifierKeys mods,int clicks=1) {
    const auto now=juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(),p,mods,1,0,0,0,0,&c,&c,now,p,now,clicks,true};
}
struct Gestures:juce::AudioProcessorParameter::Listener {
    int begin=0,end=0; void parameterValueChanged(int,float)override{}
    void parameterGestureChanged(int,bool started)override{if(started)++begin;else++end;}
};
class SuiteGuiTests final:public juce::UnitTest {
    // Every failure carries the current UI location, even prerequisite checks.
    // Keep this independent of assertion numbers, which change as coverage grows.
    juce::String zoom = "100%", pageName = "PLAY", component = "audit fixture";
    juce::String diagnostic(const juce::String& property, const juce::String& expected,
                            const juce::String& actual) const {
        return "zoom=" + zoom + " page=" + pageName + " component=" + component + " / "
            + property + ": expected=" + expected + ", actual=" + actual;
    }
    void expect(bool actual, const juce::String& property) {
        juce::UnitTest::expect(actual, diagnostic(property, "true", actual ? "true" : "false"));
    }
    template<class T> void expectEquals(T actual, T expected, const juce::String& property) {
        juce::UnitTest::expectEquals(actual, expected, diagnostic(property, juce::String(expected), juce::String(actual)));
    }
    template<class T> void expectWithinAbsoluteError(T actual, T expected, T tolerance, const juce::String& property) {
        juce::UnitTest::expectWithinAbsoluteError(actual, expected, tolerance,
            diagnostic(property, juce::String(expected) + " +/- " + juce::String(tolerance), juce::String(actual)));
    }
public:
    SuiteGuiTests():UnitTest("YOI-BOI phase-2 GUI audit","YOI-BOI UI audit"){}
    void runTest()override {
        // UnitTestRunner has no current result until beginTest. Even fixture
        // setup checks must belong to a subtest (addPass/addFail otherwise crash).
        beginTest("Audit fixture and editor setup");
        const auto require=[this](bool ok,const juce::String& message){expect(ok,message);return ok;};
        TemporaryUi temp; YoiBoiProcessor processor(temp.root); auto cb=processor.makeEditorCallbacks();
        const auto longName=juce::String("An exceptionally long vowel adventure with a complete name");
        if(!require(cb.savePresetInFolder(longName,"My long Ideas folder"),"long-name USER preset saved"))return;
        int generations=0; auto realNew=cb.newYoi; cb.newYoi=[&]{++generations;realNew();};
        YoiBoiEditor editor(processor,processor.parameters(),cb); EditorPeer peer(editor);
        if(!require(peer.isOpen(),"The off-screen editor peer opens"))return;
        beginTest("Preset row geometry, minimum key hits and fixed menus at every zoom/page");
        for(float scale:{.9f,1.f,1.25f,1.5f}) {
            zoom=juce::String(juce::roundToInt(scale*100))+"%";
            editor.setSize(juce::roundToInt(1055*scale),juce::roundToInt(717*scale));
            for(const auto* page:{"PLAY","SHAPE","MOD","LIBRARY"}) {
                pageName=page; component=page;
                expect(click(editor,page),"page opens"); auto* name=control<juce::Button>(editor,"Preset name");
                component="Preset name"; expect(name,"button exists"); if(!name)continue;
                // Integer getLocalArea expands both rectangles outward at a
                // fractional zoom. Adjacent hits then falsely overlap by 1 px.
                // Check their precise transformed edges; parent-space overlap
                // checks below still reject real overlapping hit targets.
                const auto nameBounds=editor.getLocalArea(name,name->getLocalBounds().toFloat());
                const int pageIndex = juce::String(page)=="PLAY" ? 0 : juce::String(page)=="SHAPE" ? 1 : juce::String(page)=="MOD" ? 2 : 3;
                expect(name->getBounds()==ui::presetLayout(pageIndex).name,"restored page-specific name bounds");
                expectWithinAbsoluteError(float(name->getProperties()["fontSize"]),ui::heroPresetPage(pageIndex)?42.f:pageIndex==3?15.f:17.f,.01f,"restored preset name/title font height px");
                auto* meter=control<juce::Button>(editor,"BAR = METER");
                expect(meter,"METER control exists");
                if (meter) expect(juce::String(page)=="MOD" || !meter->isVisible(),"METER never covers another page");
                float right=nameBounds.getRight();
                for(const auto* key:{"Preset menu","Random preset","Previous preset","Next preset","Save preset"}) {
                    component=key;
                    auto* button=control<juce::Button>(editor,key); expect(button && button->isVisible(),"button exists and is visible"); if(!button)continue;
                    const auto b=editor.getLocalArea(button,button->getLocalBounds().toFloat());
                    expect(b.getHeight()>=juce::roundToInt(27*scale)-1,"hit height expected >= "+juce::String(juce::roundToInt(27*scale)-1)+", actual="+juce::String(b.getHeight()));
                    expect(b.getX()>=right-.001f,"left edge expected >= "+juce::String(right)+" (0.001 px tolerance), actual="+juce::String(b.getX())); right=b.getRight();
                    expect(!button->getWantsKeyboardFocus(),"keyboard focus disabled");
                    expectWithinAbsoluteError(button->getLookAndFeel().getPopupMenuFont().getHeight(),16.f,.01f,"native menu font height px");
                    expect(!button->getLookAndFeel().shouldPopupMenuScaleWithTargetComponent(vfd::ui::menuOptions(*button)),"native menu does not scale");
                }
                component="Preset name"; expect(name->getTooltip().contains(longName),"tooltip expected full name="+longName+", actual="+name->getTooltip());
                for (const auto* opener : {"Preset name", "Preset menu"}) {
                    component=opener;
                    auto* button=control<juce::Button>(editor,opener);
                    expect(button,"native menu opener exists");
                    if (button) {
                        const auto menu=observeNativeMenu(*button);
                        expect(menu.present,"native popup exists immediately after opening");
                        expect(menu.floating,"native popup is a separate top-level peer");
                        expectWithinAbsoluteError(menu.fontHeight,16.f,.01f,"actual popup font height px");
                    }
                }
                component="Preset name";
                // The art-plane keys must not borrow a sibling's pointer area.
                auto* parent=name->getParentComponent();expect(parent,"art-plane parent exists");if(!parent)continue;
                for (auto* sibling : parent->getChildren()) {
                    auto* key = dynamic_cast<juce::Button*>(sibling); if (!key || !key->isVisible()) continue;
                    for (auto* other : parent->getChildren())
                        if (other != key && other->isVisible())
                        {
                            component=key->getTitle()+" / "+other->getTitle();
                            expect(!key->getBounds().intersects(other->getBounds()), "disjoint hit bounds: "+key->getBounds().toString()+" / "+other->getBounds().toString());
                        }
                }
                component="window corners";
                expect(corners(render(editor)),"Only device material/transparent rounded rim at window corners");
            }
            pageName="PLAY"; component="PLAY"; expect(click(editor,"PLAY"),"page opens");
            for(const auto* key:{"Compare slot A","Compare slot B","Copy compare slot","Interface zoom and settings","INFO"}) {
                component=key; auto* button=control<juce::Button>(editor,key); expect(button,"button exists"); if(!button)continue;
                const auto bounds=editor.getLocalArea(button,button->getLocalBounds());
                expect(bounds.getHeight()>=juce::roundToInt(27*scale)-1,"hit height expected >= "+juce::String(juce::roundToInt(27*scale)-1)+", actual="+juce::String(bounds.getHeight()));
                button->setState(juce::Button::buttonNormal); const auto up=hash(render(*button));
                button->setState(juce::Button::buttonDown); expect(hash(render(*button))!=up,"Held key changes immediately");
                button->setState(juce::Button::buttonNormal); expect(hash(render(*button))==up,"Release restores cap");
            }
            pageName="INFO"; component="INFO"; expect(click(editor,"INFO"),"page opens"); auto* page=control<vfd::InfoOverlay>(editor,"VFD Info Page"); expect(page,"shared overlay exists");
            if(page) {expect(page->getParentComponent()==&editor,"parent is untransformed editor");
                expectEquals(page->getBounds().toString(),editor.getLocalBounds().toString(),"overlay bounds");
                auto* content=page->scrollViewport().getViewedComponent();expect(content,"viewport content exists");
                if(content) {
                    expect(content->getTransform().isIdentity(),"content transform is identity");
                    for (const auto* caption : {"ABOUT YOI-BOI","EXECUTIVE PRODUCERS","SUPPORT THE WORK"}) {
                        component=caption; auto* label=control<juce::Label>(*content,caption);
                        expect(label,"caption exists");
                        if(label) expectWithinAbsoluteError(label->getFont().getHeight(),11.f,.01f,"shared INFO caption height px");
                    }
                }
                page->dismiss();}
        }
        editor.setSize(1055,717);
        zoom="100%"; pageName="MOD"; component="MOD";
        beginTest("MOD hides inactive controls, restores them when relevant, and keeps values");
        expect(click(editor,"MOD"),"page opens");
        auto* rate=control<juce::ComboBox>(editor,"Talk rate"); auto* feel=control<juce::ComboBox>(editor,"Talk feel");
        auto* time=control<juce::Slider>(editor,"Pitch drop time"); auto* level=control<juce::Slider>(editor,"Consonant level");
        component="Talk rate / Talk feel / Pitch drop time / Consonant level";
        expect(rate && feel && time && level,"all conditional controls exist");
        const auto set=[&](const char* id,float v){auto* p=processor.parameters().getParameter(id);
            component=id; if(!require(p!=nullptr,"parameter exists"))return false;
            p->setValueNotifyingHost(p->convertTo0to1(v));pump();return true;};
        if(rate && feel && time && level) {
            if(!set("talk_rate",3) || !set("talk_feel",2))return;
            for(int mode=0;mode<4;++mode) {if(!set("talk_mode",float(mode)))return;
                component="Talk rate"; expectEquals(int(rate->isVisible()),int(mode==1),"visible at talk_mode="+juce::String(mode));
                component="Talk feel"; expectEquals(int(feel->isVisible()),int(mode==1),"visible at talk_mode="+juce::String(mode));}
            auto* rateValue=processor.parameters().getRawParameterValue("talk_rate");
            auto* feelValue=processor.parameters().getRawParameterValue("talk_feel");
            component="talk_rate / talk_feel"; if(!require(rateValue && feelValue,"raw parameter values exist"))return;
            component="Talk rate"; expectEquals(int(rateValue->load()),3,"retained stored choice");
            component="Talk feel"; expectEquals(int(feelValue->load()),2,"retained stored choice");
            const auto retainedTime=time->getValue(), retainedLevel=level->getValue();
            for (float pitch : {0.f,.1f,-.1f,12.f,-12.f,0.f}) {
                if(!set("pitch_env",pitch))return;
                component="Pitch drop time";
                expectEquals(int(time->isVisible()),int(pitch!=0.f),"visible for pitch_env request="+juce::String(pitch)
                    +", actual stored="+juce::String(processor.parameters().getRawParameterValue("pitch_env")->load(),9));
                expectEquals(time->getValue(),retainedTime,"TIME retained while hiding/restoring");
            }
            if(!set("consonant",0))return; component="Consonant level"; expect(!level->isVisible(),"hidden when consonant=0");
            if(!set("consonant",2))return; component="Consonant level"; expect(level->isVisible(),"visible when consonant=2");
            expectEquals(level->getValue(),retainedLevel,"LEVEL retained while hiding/restoring");
        }
        beginTest("METER leaves other pages clear after an applicable MOD state");
        component="METER";
        auto* meter=control<juce::Button>(editor,"BAR = METER"); expect(meter,"control exists");
        if (meter) {
            if (!set("talk_mode",1)) return;
            expect(meter->isVisible(),"visible for synced talk on MOD");
            for (const auto* otherPage : {"SHAPE","LIBRARY","PLAY"}) {
                pageName=otherPage; expect(click(editor,otherPage),"page opens");
                expect(!meter->isVisible(),"MOD pill is hidden outside MOD");
            }
            pageName="MOD"; expect(click(editor,"MOD"),"page opens");
            expect(meter->isVisible(),"applicable pill returns on MOD");
            if (!set("talk_mode",0) || !set("sync",0)) return;
            expect(!meter->isVisible(),"inapplicable pill hides on MOD too");
        }
        beginTest("Library columns retain full-name/folder hover and row actions");
        pageName="LIBRARY"; component="LIBRARY";
        expect(click(editor,"LIBRARY"),"page opens"); auto* search=control<juce::TextEditor>(editor,"Search sounds");
        auto* list=control<juce::ListBox>(editor,"Presets. Select a row, then double-click it or press LOAD.");
        component="Search sounds / Presets"; expect(search && list,"search and preset list exist"); if(search&&list){search->setText("exceptionally",true);pump();
            component="Presets"; expectEquals(list->getRowHeight(),27,"restored column row height px");auto* model=list->getListBoxModel();expect(model,"list model exists");
            if(model){expectEquals(model->getNumRows(),1,"matching rows");
                if(model->getNumRows()>0){expect(model->getTooltipForRow(0).contains(longName),"tooltip full name expected="+longName+", actual="+model->getTooltipForRow(0));
                    expect(model->getTooltipForRow(0).contains("My long Ideas folder"),"tooltip folder expected=My long Ideas folder, actual="+model->getTooltipForRow(0));}}}
        beginTest("Shared arrows and shuffle ignore a search with no matches and preserve locks");
        if(search){search->setText("no-such-vowel-947823",true);pump();}
        component="saved preset bank"; const auto bank=cb.listPresets();if(!require(bank.size()>1,"preset count expected >= 2, actual="+juce::String(int(bank.size()))))return;
        cb.loadPreset(bank.back().id);pump();
        component="Next preset"; expect(click(editor,"Next preset"),"click succeeds");expectEquals(cb.currentPatchName(),bank.front().name,"wraps to first saved name");
        component="Previous preset"; expect(click(editor,"Previous preset"),"click succeeds");expectEquals(cb.currentPatchName(),bank.back().name,"wraps to last saved name");
        component="MOUTH"; auto* mouthParameter=processor.parameters().getParameter("mouth");if(!require(mouthParameter!=nullptr,"parameter exists"))return;
        cb.setLock(0,true); const float mouth=mouthParameter->getValue();
        for(int n=0;n<12;++n){const auto name=cb.currentPatchName();component="Random preset roll "+juce::String(n+1);
            expect(click(editor,"Random preset"),"click succeeds");expect(cb.currentPatchName()!=name,"name differs from="+name+", actual="+cb.currentPatchName());
            component="MOUTH roll "+juce::String(n+1); expectEquals(mouthParameter->getValue(),mouth,"locked value");}
        beginTest("Value dragging, stationary Shift changes, wheel immunity and double-click typing");
        pageName="PLAY"; component="PLAY"; expect(click(editor,"PLAY"),"page opens"); auto* knob=control<juce::Slider>(editor,"MOUTH");
        component="MOUTH"; expect(knob,"knob exists");
        if(knob){
            cb.setLock(0,false); cb.setParameterLock("mouth",false); pump();
            component="Lock MOUTH"; auto* lock=control<juce::Button>(editor,"Lock MOUTH");expect(lock,"lock button exists");
            const auto unlockedKnob=hash(render(*knob));const auto unlockedLock=lock?hash(render(*lock)):0;
            cb.setParameterLock("mouth",true);pump();
            component="MOUTH"; expect(hash(render(*knob))==unlockedKnob,"knob pixels unchanged by lock; expected hash="+juce::String(unlockedKnob)+", actual="+juce::String(hash(render(*knob))));
            component="Lock MOUTH"; if(lock)expect(hash(render(*lock))!=unlockedLock,"locked glyph differs from unlocked hash="+juce::String(unlockedLock)+", actual="+juce::String(hash(render(*lock))));
            cb.setParameterLock("mouth",false);pump();
            juce::Label* value=nullptr;for(auto* c:knob->getChildren())if(auto* l=dynamic_cast<juce::Label*>(c))value=l;
            component="MOUTH value"; expect(value,"value label exists"); if(value){
                expect(value->getFont().getTypefaceName().contains("Chakra Petch"),"embedded Chakra Petch value face");
                expectWithinAbsoluteError(value->getFont().getHeight(),17.f,.01f,"quieter original value height px");
                expect(value->getJustificationType()==juce::Justification::centred,"whole value centred under knob");
                knob->setValue(.09,juce::sendNotificationSync);expectEquals(value->getText(),juce::String("9%"),"percent unit is attached");
                knob->setValue(.99,juce::sendNotificationSync);expectEquals(value->getText(),juce::String("99%"),"two-digit percent formatting");
                knob->setValue(.5,juce::sendNotificationSync);Gestures gestures;auto* p=mouthParameter;p->addListener(&gestures);
                const auto left=juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),fine=juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier|juce::ModifierKeys::shiftModifier);
                value->mouseDown(event(*value,{40,12},left));value->mouseDrag(event(*value,{40,-13},left));const auto normal=p->getValue();
                expectWithinAbsoluteError(normal,.6f,.002f,"25 px normal delta / 250 px");
                value->mouseDrag(event(*value,{40,-13},fine));expectEquals(p->getValue(),normal,"stationary Shift press retains value");
                value->mouseDrag(event(*value,{40,-38},fine));expectWithinAbsoluteError(p->getValue()-normal,.01f,.002f,"25 px new Shift delta at 0.1x / 250 px");
                const auto precise=p->getValue();value->mouseDrag(event(*value,{40,-38},left));expectEquals(p->getValue(),precise,"stationary Shift release retains value");
                static_cast<juce::Component*>(value)->mouseUp(event(*value,{40,-38},{}));expectEquals(gestures.begin,1,"host gesture begins");expectEquals(gestures.end,1,"host gesture ends");
                juce::MouseWheelDetails wheel;wheel.deltaY=1;wheel.deltaX=.8f;knob->mouseWheelMove(event(*knob,{40,40},{}),wheel);expectEquals(p->getValue(),precise,"wheel leaves knob value unchanged");
                static_cast<juce::Component*>(value)->mouseDoubleClick(event(*value,{40,12},{},2));expect(value->isBeingEdited(),"double-click opens typing");value->hideEditor(true);p->removeListener(&gestures);
                knob->setValue(.95,juce::sendNotificationSync);
                value->mouseDown(event(*value,{40,12},left));
                value->mouseDrag(event(*value,{40,-113},left));expectEquals(p->getValue(),1.f,"drag clamps at maximum");
                value->mouseDrag(event(*value,{40,-88},fine));expectWithinAbsoluteError(p->getValue(),.99f,.002f,"fine reversal uses current anchor at maximum");
                static_cast<juce::Component*>(value)->mouseUp(event(*value,{40,-88},{}));
                for (auto mods : {juce::ModifierKeys(),juce::ModifierKeys(juce::ModifierKeys::shiftModifier)}) {
                    const auto beforeWheel=p->getValue();
                    for (auto delta : {juce::Point<float>(1,0),{0,1},{.8f,1},{0,-1}}) {
                        wheel.deltaX=delta.x;wheel.deltaY=delta.y;
                        knob->mouseWheelMove(event(*knob,{40,40},mods),wheel);
                        value->mouseWheelMove(event(*value,{40,12},mods),wheel);
                        expectEquals(p->getValue(),beforeWheel,"wheel delta="+delta.toString()+", Shift="+juce::String(int(mods.isShiftDown())));
                    }
                }
                static_cast<juce::Component*>(value)->mouseDoubleClick(event(*value,{40,12},{},2));
                expect(value->isBeingEdited(),"second double-click reopens typing");
                if(auto* typing=value->getCurrentTextEditor())typing->setText("37%",false);
                value->hideEditor(false);
                expectWithinAbsoluteError(p->getValue(),.37f,.002f,"typed value commits through the attachment");
                knob->mouseDoubleClick(event(*knob,{40,40},{},2));
                expectWithinAbsoluteError(p->getValue(),p->getDefaultValue(),.002f,"knob double-click retains default-reset convention");
                expect(!value->isBeingEdited(),"knob double-click leaves typing closed");
            }}
        beginTest("Inherited value labels use the themed double-click readout on every macro and numeric strip");
        for (const auto* title : {"MOUTH","SIZE","BITE","DIRT","LENGTH","SUB","Glide","Output"}) {
            component=juce::String(title)+" value";
            auto* slider=control<juce::Slider>(editor,title);
            expect(slider,"slider exists"); if(!slider)continue;
            juce::Label* value=nullptr;
            for(auto* child:slider->getChildren())if(auto* label=dynamic_cast<juce::Label*>(child))value=label;
            expect(value,"value label exists"); if(!value)continue;
            expect(!value->isEditableOnSingleClick(),"single-click retains drag-only readout");
            expect(value->isEditableOnDoubleClick(),"double-click typing enabled");
            expect(!value->getWantsKeyboardFocus(),"readout leaves keyboard to host outside typing");
            expectWithinAbsoluteError(value->getFont().getHeight(),17.f,.01f,"themed readout font height px");
        }
        beginTest("All-locked NEW retains identity/undo and gives the standard reason");
        for(int i=0;i<6;++i)cb.setLock(i,true);pump();const auto before=cb.currentPatchName();const auto undo=cb.canUndo();
        component="NEW YOI"; expect(click(editor,"NEW YOI"),"all-locked key explains lock");expectEquals(generations,0,"generation callbacks");expectEquals(cb.currentPatchName(),before,"retained preset identity");expectEquals(int(cb.canUndo()),int(undo),"retained undo availability");
        auto* newKey=control<juce::Button>(editor,"NEW YOI");expect(newKey && newKey->getTooltip()==vfd::ui::allLockedMessage,"tooltip expected="+juce::String(vfd::ui::allLockedMessage)+", actual="+(newKey?newKey->getTooltip():"missing key"));
        beginTest("Stopped silence parks markers, no unchanged display invalidations, hidden polling is 250 ms");
        {
            TemporaryUi idleTemp; YoiBoiProcessor idleProcessor(idleTemp.root); auto callbacks=idleProcessor.makeEditorCallbacks();
            vfd::ui::AudioActivity activity; callbacks.audioActivity=&activity; float phase=.2f; callbacks.gesturePhase=[&]{return phase;};
            YoiBoiEditor quiet(idleProcessor,idleProcessor.parameters(),callbacks); EditorPeer quietPeer(quiet);pump();
            if(!require(quietPeer.isOpen(),"The idle editor peer opens"))return;
            component="idle device"; auto* device=quiet.getChildComponent(0);expect(device,"art-plane component exists");
            if(device){activity.observe(.5f,false,vfd::ui::monotonicMs());pump();
                expectWithinAbsoluteError(float(device->getProperties()["uiMarkerPhase"]),.2f,.001f,"active marker phase");
                pump(300);phase=.8f;const int invalidations=int(device->getProperties()["uiDisplayInvalidations"]);pump(100);
                expectWithinAbsoluteError(float(device->getProperties()["uiMarkerPhase"]),.2f,.001f,"stopped silent marker phase");
                expectEquals(int(device->getProperties()["uiDisplayInvalidations"]),invalidations,"idle display invalidations");
                activity.observe(0,true,vfd::ui::monotonicMs());pump();
                expectWithinAbsoluteError(float(device->getProperties()["uiMarkerPhase"]),.8f,.001f,"resumed marker phase");
                quiet.setVisible(false);pump(300);expectEquals(int(device->getProperties()["uiPollInterval"]),250,"hidden poll interval ms");
                quiet.setVisible(true);pump(300);expectEquals(int(device->getProperties()["uiPollInterval"]),33,"visible poll interval ms");
            }
        }
        beginTest("Save retains typed name/folder on failure, retries from the same panel");
        component="Save preset"; const auto blocked=temp.root.getChildFile("Blocked");expect(blocked.replaceWithText("blocks folder"),"blocking file created");
        expect(click(editor,"Save preset"),"save dialog opens");ModalCleanup modal;
        modal.window=dynamic_cast<juce::DialogWindow*>(juce::Component::getCurrentlyModalComponent());expect(modal.window!=nullptr,"modal save window exists");
        if(modal.window){juce::Component::SafePointer<vfd::ui::PresetSavePanel> panel=dynamic_cast<vfd::ui::PresetSavePanel*>(modal.window->getContentComponent());expect(panel!=nullptr,"save panel exists");
            if(panel){panel->nameEditor().setText("Keep every letter",false);panel->folderEditor().setText("Blocked",false);panel->submit();pump();
                if(!require(panel!=nullptr && modal.window!=nullptr,"A failed save retains its panel and window"))return;
                expect(panel->state().nameBoxOpen(),"name box retained after failure");expect(!panel->state().reason.empty(),"failure reason is nonempty");expectEquals(panel->nameEditor().getText(),juce::String("Keep every letter"),"typed name retained");
                expectEquals(panel->folderEditor().getText(),juce::String("Blocked"),"typed folder retained");expect(blocked.deleteFile(),"blocking file removed");
                if(panel->state().nameBoxOpen()){
                    expect(click(editor,"Save preset"),"retry succeeds from same panel");expectEquals(cb.currentPatchName(),juce::String("Keep every letter"),"saved identity");
                    expect(modal.window==nullptr,"Successful retry deletes the async save window");
                }
            }
        } pump();
    }
};
static SuiteGuiTests suiteGuiTests;
} // namespace
bool snapshotSuiteAudit(const juce::File& destination) {
    if(destination.createDirectory().failed())return false;
    TemporaryUi temp; YoiBoiProcessor processor(temp.root);auto cb=processor.makeEditorCallbacks();
    for(const auto& item:cb.listPresets())if(item.name=="Tape Bounce II")cb.loadPreset(item.id);
    if(!cb.savePresetInFolder("An exceptionally long vowel adventure with a complete name","My long Ideas folder"))return false;
    BounceInfo bounces;bounces.total=16;bounces.done=16;bounces.folder=temp.root.getChildFile("bounce-shots");if(bounces.folder.createDirectory().failed())return false;
    for(int i=0;i<16;++i){const auto file=bounces.folder.getChildFile(juce::String(i+1)+".wav");if(!file.replaceWithData("",0))return false;bounces.files.push_back(file);bounces.names.push_back("Vowel adventure "+juce::String(i+1));}
    cb.bounceInfo=[bounces]{return bounces;}; YoiBoiEditor editor(processor,processor.parameters(),cb); EditorPeer peer(editor);int count=0;
    if(!peer.isOpen())return false;
    const auto shot=[&](const juce::String& name){pump();++count;return write(render(editor),destination.getChildFile(name+".png"));};
    const auto set=[&](const char* id,float value){auto* p=processor.parameters().getParameter(id);if(!p)return false;
        p->setValueNotifyingHost(p->convertTo0to1(value));pump();return true;};
    for(float scale:{.9f,1.f,1.5f}){editor.setSize(juce::roundToInt(1055*scale),juce::roundToInt(717*scale));const auto prefix=juce::String(juce::roundToInt(scale*100))+"-";
        if(!click(editor,"PLAY") || !shot(prefix+"play") || !corners(render(editor)))return false;
        juce::Component::SafePointer<juce::Button> compare=control<juce::Button>(editor,"Copy compare slot");if(!compare)return false;
        compare->setState(juce::Button::buttonDown);if(!shot(prefix+"copy-held") || !compare)return false;compare->setState(juce::Button::buttonNormal);
        if(!click(editor,"SHAPE")||!shot(prefix+"shape"))return false;
        if(!click(editor,"MOD"))return false;
        if(!set("pitch_env",0) || !set("consonant",0))return false;
        for(int mode=0;mode<4;++mode){if(!set("talk_mode",float(mode)) || !shot(prefix+"mod-"+juce::String(mode)))return false;}
        if(!set("pitch_env",12) || !set("consonant",2) || !shot(prefix+"mod-active-fields"))return false;
        if(!click(editor,"LIBRARY")||!shot(prefix+"library")||!click(editor,"BOUNCES")||!shot(prefix+"bounces"))return false;
        if(!click(editor,"INFO"))return false;juce::Component::SafePointer<vfd::InfoOverlay> info=control<vfd::InfoOverlay>(editor,"VFD Info Page");
        if(!info || !info->scrollViewport().getViewedComponent())return false;
        info->scrollViewport().setViewPosition(0,0);if(!shot(prefix+"info-top") || !info)return false;
        info->scrollViewport().setViewPosition(0,10000);if(!shot(prefix+"info-footer") || !info)return false;info->dismiss();
    }
    editor.setSize(1055,717);if(!click(editor,"MOD"))return false;cb.loadPreset("factory:0");if(!shot("100-mod-original"))return false;
    std::cout<<"Suite audit snapshots: "<<count<<" written; corner checks passed\n";return true;
}
} // namespace yoiboi
