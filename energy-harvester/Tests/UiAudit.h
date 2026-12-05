#include "UiAuditResults.h"
#include "Ui/PresetSavePanel.h"
#include "BinaryData.h"

// Claude only. Component calls and synthetic events; never moves the real pointer.
static int runUiAudit(const juce::File& folder){
    UiAuditResults results(std::cout);
    const auto check=[&](bool ok,const std::string& message){results.check(ok,message);};
    // Keep screenshot failures in the same report instead of using the host
    // suite's throwing snapshot helper and stopping at the first failed write.
    const auto snapshot=[&](juce::Component& component,const juce::File& file,float zoom=1.f){
        auto image=component.createComponentSnapshot(component.getLocalBounds(),true,zoom);
        juce::FileOutputStream stream(file);bool saved=false;
        if(stream.openedOk()){
            stream.setPosition(0);stream.truncate();
            saved=juce::PNGImageFormat().writeImageToStream(image,stream);
        }
        check(saved,"native screenshot saved: "+file.getFileName().toStdString());
    };
    juce::ScopedJuceInitialiser_GUI gui;
    check(folder.createDirectory().wasOk(),"audit output folder is available");
    const auto scratch=folder.getChildFile("scratch-presets");
    setenv("ENERGY_HARVESTER_PRESET_ROOT",scratch.getFullPathName().toRawUTF8(),1);
    EnergyHarvesterProcessor p;EnergyHarvesterEditor editor(p);
    for(int scale:{90,100,125,150}){
        const auto scaleContext=std::to_string(scale)+"%";
        editor.setSize(518*scale/100,691*scale/100);
        for(int page=0;page<4;++page){
            results.context=scaleContext+" page "+std::to_string(page);
            editor.showPageForTesting(page);editor.previewTime(0);
            auto* harvest=named(editor,"HARVEST");
            check(harvest&&harvest->isVisible(),"HARVEST stays visible on every screen page");
            snapshot(editor,folder.getChildFile("page-"+juce::String(page)+"-"+juce::String(scale)+".png"));
            if(page>=2){
                editor.scrollSetupForTesting(true);
                snapshot(editor,folder.getChildFile("page-"+juce::String(page)+"-bottom-"+juce::String(scale)+".png"));
            }
        }
        results.context=scaleContext+" preset row";
        editor.showPageForTesting(0);
        std::vector<std::pair<std::string,juce::Rectangle<int>>> row;
        for(const char* name:{"PRESET","PRESET MENU","RANDOM PRESET","PREVIOUS PRESET","NEXT PRESET","SAVE PRESET"}){
            auto* key=dynamic_cast<juce::Button*>(named(editor,name));
            check(key!=nullptr,std::string(name)+" key exists");
            if(!key)continue; // A missing key must not hide the remaining checks.
            const auto rect=editor.getLocalArea(key,key->getLocalBounds());
            const int minimum=scale==90?24:27*scale/100;
            check(rect.getWidth()>=minimum&&rect.getHeight()>=minimum,std::string(name)+" meets scaled minimum target size");
            for(const auto& before:row)
                check(!before.second.intersects(rect),"preset targets are disjoint: "+before.first+" / "+name);
            row.emplace_back(name,rect);
            check(!key->getWantsKeyboardFocus(),std::string(name)+" leaves DAW focus alone");
        }
        if(auto* menu=named(editor,"PRESET MENU"))
            snapshot(*menu,folder.getChildFile("chevron-"+juce::String(scale)+".png"),float(editor.getWidth())/518);
        if(auto* shuffle=dynamic_cast<juce::Button*>(named(editor,"RANDOM PRESET"))){
            auto up=shuffle->createComponentSnapshot(shuffle->getLocalBounds());
            shuffle->setState(juce::Button::buttonDown);
            auto held=shuffle->createComponentSnapshot(shuffle->getLocalBounds());
            check(held.getPixelAt(shuffle->getWidth()/2,shuffle->getHeight()/2).getBrightness()<up.getPixelAt(shuffle->getWidth()/2,shuffle->getHeight()/2).getBrightness(),"held key darkens immediately");
            snapshot(editor,folder.getChildFile("held-"+juce::String(scale)+".png"));
            shuffle->setState(juce::Button::buttonNormal);
        }
        results.context=scaleContext+" INFO";
        auto* info=dynamic_cast<juce::Button*>(named(editor,"INFO"));
        check(info&&bool(info->onClick),"INFO opener exists");
        if(info&&info->onClick)info->onClick();
        auto* overlay=dynamic_cast<vfd::InfoOverlay*>(named(editor,"VFD Info Page"));
        check(overlay&&overlay->isVisible()&&overlay->getParentComponent()==&editor&&overlay->getTransform().isIdentity(),"INFO lives outside art zoom");
        if(overlay){
            auto& view=overlay->scrollViewport();
            check(view.getViewPositionY()==0,"INFO opens at the top after the previous bottom capture");
            for(const auto* name:{"ABOUT ENERGY HARVESTER","Close info"}){
                auto* header=named(*overlay,name);
                check(header&&view.getViewArea().contains(view.getViewedComponent()->getLocalArea(header,header->getLocalBounds())),std::string("INFO opens with its shared header visible: ")+name);
            }
            snapshot(editor,folder.getChildFile("info-top-"+juce::String(scale)+".png"));
            overlay->scrollViewport().setViewPosition(0,10000);
            snapshot(editor,folder.getChildFile("info-bottom-"+juce::String(scale)+".png"));
            overlay->dismiss();
        }
        results.context=scaleContext+" device";
        auto image=editor.createComponentSnapshot(editor.getLocalBounds());
        for(auto point:{image.getBounds().getTopLeft(),image.getBounds().getTopRight().translated(-1,0),image.getBounds().getBottomLeft().translated(0,-1),image.getBounds().getBottomRight().translated(-1,-1)}){
            auto c=image.getPixelAt(point.x,point.y);
            check(c.isOpaque()&&c.getBrightness()>.02f,"corners contain the cropped device at "+std::to_string(point.x)+","+std::to_string(point.y));
        }
        auto& look=editor.menuLookForTesting();
        check(std::abs(look.getPopupMenuFont().getHeight()-16)<.01f&&!look.shouldPopupMenuScaleWithTargetComponent({}),"menus stay 16 px independently of zoom");
    }
    results.context="long preset name";
    editor.setSize(518,691);editor.showPageForTesting(0);
    p.setPresetLabel("A very long folder","A very long title that will ellipsize instead of squeezing");editor.previewTime(0);
    auto* preset=dynamic_cast<juce::Button*>(named(editor,"PRESET"));
    check(preset&&preset->getTooltip().contains("A very long title"),"long name hover contains full identity");
    snapshot(editor,folder.getChildFile("long-name.png"));
    // Exact direct gestures, including Shift changes at a stationary pointer and wheel rejection.
    results.context="slider gestures";
    auto* slider=dynamic_cast<juce::Slider*>(named(editor,"FX AMOUNT"));
    check(slider!=nullptr,"FX slider exists");
    if(slider){
        slider->setValue(50,juce::dontSendNotification);
        const auto event=[&](juce::Point<float> at,bool shift){return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),at,juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier|(shift?juce::ModifierKeys::shiftModifier:0)),1,0,0,0,0,slider,slider,juce::Time::getCurrentTime(),{10,10},juce::Time::getCurrentTime(),1,true);};
        slider->mouseDown(event({10,10},false));slider->mouseDrag(event({32,10},false));
        const double before=slider->getValue();slider->mouseDrag(event({32,10},true));
        check(slider->getValue()==before,"Shift press at rest has no jump");
        slider->mouseDrag(event({54,10},true));
        check(std::abs(slider->getValue()-before-1)<.02,"Shift new movement is one tenth");
        slider->mouseDrag(event({54,10},false));const double after=slider->getValue();
        check(std::abs(after-before-1)<.02,"Shift release has no jump");
        slider->mouseUp(event({54,10},false));
        juce::MouseWheelDetails wheel;wheel.deltaY=1;slider->mouseWheelMove(event({54,10},false),wheel);
        check(slider->getValue()==after,"wheel never edits slider");
    }
    results.context="preset save failure";
    const auto face=juce::Typeface::createSystemTypefaceFor(BinaryData::ChakraPetchSemiBold_ttf,BinaryData::ChakraPetchSemiBold_ttfSize);
    energy::ui::PresetSaveContent content(energy::presets::saveBackend(scratch,"Bad",p.currentValues()),"Keep typing",face);
    auto& panel=content.panel;
    panel.setFolderField("../bad",[&](const juce::String& f){return energy::presets::saveBackend(scratch,f,p.currentValues());});panel.submit();
    check(panel.state().nameBoxOpen()&&panel.nameEditor().getText()=="Keep typing"&&panel.folderEditor().getText()=="../bad"&&!panel.state().reason.empty(),"save failure retains both fields and reason");
    for(int scale:{90,100,125,150}){
        content.setScale(float(518*scale/100)/518);
        snapshot(content,folder.getChildFile("save-error-"+juce::String(scale)+".png"));
        if(scale==100)snapshot(content,folder.getChildFile("save-error.png"));
    }
    // Freeze through repeated silent callbacks without depending on a real clock wait.
    results.context="silent standby";
    p.prepareToPlay(48000,128);p.apvts.getParameter("harvest")->setValueNotifyingHost(1);p.audioActivity.seen.store(0);
    for(int i=0;i<100;++i){process(p,128);editor.stepAnimationForTesting(.033);}
    auto first=editor.createComponentSnapshot(editor.getLocalBounds());
    for(int i=0;i<10;++i){process(p,128);editor.stepAnimationForTesting(.033);}
    auto second=editor.createComponentSnapshot(editor.getLocalBounds());
    bool same=first.isValid()&&second.isValid()&&first.getBounds()==second.getBounds();
    for(int y=0;same&&y<first.getHeight();++y)for(int x=0;same&&x<first.getWidth();++x)same=first.getPixelAt(x,y)==second.getPixelAt(x,y);
    check(same,"silent callbacks produce an identical standby image");snapshot(editor,folder.getChildFile("standby.png"));
    check(!scratch.exists()||scratch.deleteRecursively(),"scratch preset cleanup succeeds");
    return results.finish();
}
