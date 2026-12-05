#pragma once
#include "UI/ShiftyEditor.h"
#include "VfdInfo.h"
#include <iostream>

namespace shifty::audit {
inline juce::Component* named(juce::Component& root,const juce::String& name) {
    if(root.getName()==name)return &root;
    for(auto* c:root.getChildren())if(auto* found=named(*c,name))return found;
    return nullptr;
}
// Claude-only GUI mode. Every interaction is a Component/Slider/Button call. No pointer movement.
inline int run(const juce::File& shots) {
    int checks=0,failures=0;
    auto expect=[&](bool ok,const juce::String& text){++checks;if(!ok){++failures;std::cerr<<"FAIL "<<text<<'\n';}};
    shots.createDirectory();const auto scratch=shots.getChildFile("preset-scratch");
    ShiftyProcessor p;p.setUserDataRootForTesting(scratch);
    ShiftyEditor e(p);e.setVisible(true);
    auto shot=[&](const juce::String& name) {
        const auto im=e.createComponentSnapshot(e.getLocalBounds(),true,2);
        juce::Image shell(juce::Image::ARGB,im.getWidth(),im.getHeight(),true);
        { juce::Graphics g(shell);g.addTransform(juce::AffineTransform::scale(2));e.paintShell(g);e.paintGlow(g); }
        const auto* info=named(e,"VFD Info Page");
        const bool dimmed=info && info->isVisible();
        juce::FileOutputStream stream(shots.getChildFile(name+".png"));
        expect(stream.openedOk() && juce::PNGImageFormat().writeImageToStream(im,stream),"snapshot "+name);
        for(const auto point:{juce::Point<int>{0,0},{im.getWidth()-1,0},{0,im.getHeight()-1},{im.getWidth()-1,im.getHeight()-1}}) {
            const auto c=im.getPixelAt(point.x,point.y);
            const auto material=shell.getPixelAt(point.x,point.y);
            // INFO intentionally dims the acrylic with a 68% black scrim. Its bottom-left
            // corner is (11,18,9), not a black backdrop. Match the composited material,
            // rather than rejecting legitimate dark acrylic with a brightness threshold.
            const auto expected=dimmed?material.overlaidWith(juce::Colours::black.withAlpha(.68f)):material;
            const auto close=[](int a,int b){return std::abs(a-b)<=1;};
            const juce::String corner=juce::String(point.y==0?"top-":"bottom-")+(point.x==0?"left":"right");
            expect(material.isOpaque() && juce::jmax(material.getRed(),material.getGreen(),material.getBlue())>=25
                && c.isOpaque() && close(c.getRed(),expected.getRed()) && close(c.getGreen(),expected.getGreen())
                && close(c.getBlue(),expected.getBlue()),"snapshot "+name+".png "+corner+" pixel ("
                    +juce::String(point.x)+","+juce::String(point.y)+") shell material: actual #"+c.toDisplayString(true)
                    +", expected #"+expected.toDisplayString(true)+(dimmed?" (INFO scrim)":""));
        }
    };
    const auto buttons=[&](const auto& self,juce::Component& root,std::vector<juce::Button*>& out)->void {
        for(auto* c:root.getChildren())if(c->isVisible()) {
            if(auto* b=dynamic_cast<juce::Button*>(c))out.push_back(b);
            self(self,*c,out);
        }
    };
    for(const double scale:{.9,1.0,1.5}) {
        const auto sz=ShiftyEditor::sizeFor(scale);e.setSize(sz.x,sz.y);
        const auto tag=juce::String(juce::roundToInt(scale*100));
        for(const auto page:{ShiftyEditor::Page::sound,ShiftyEditor::Page::voice,ShiftyEditor::Page::drive,
                ShiftyEditor::Page::motion,ShiftyEditor::Page::presets}) {
            e.showPageForTesting(page);
            for(const auto* name:{"Preset menu","Preset dropdown","Random preset","Previous preset","Next preset","Save preset","Favorite"}) {
                auto* c=named(e,name);expect(c && c->isVisible(),juce::String(name)+" visible on every page");
            }
            std::vector<juce::Button*> visible;buttons(buttons,e,visible);
            const int minimum=juce::roundToInt(27*scale);
            for(auto* b:visible) {
                // The four library rows were re-spaced to restore the approved footer margin.
                const int minHeight=b->getName().startsWith("Row favourite ")
                    ? static_cast<int>(std::floor(36.0*e.getWidth()/1008.0)) : minimum;
                expect(b->getWidth()>=minimum && b->getHeight()>=minHeight,b->getName()+" target floor");
            }
            for(auto* c:e.getChildren())if(auto* label=dynamic_cast<juce::Label*>(c);label && label->isVisible()) {
                expect(label->getFont().getTypefaceName().containsIgnoreCase("Chakra Petch"),
                    label->getName()+" uses the plug-in Chakra Petch face");
                expect(label->getText()==label->getText().trim() && !label->getText().contains("  "),
                    label->getName()+" has original unpadded units");
                expect(label->getFont().getHeight()+.01f>=10*scale,label->getName()+" restored 10px floor");
                expect(juce::GlyphArrangement::getStringWidth(label->getFont(),label->getText())<=label->getWidth()+.5f,
                    label->getName()+" value fits without squeezing");
            }
            // Component hit boxes are disjoint. Sliders and their forwarding labels intentionally share a control.
            for(size_t i=0;i<visible.size();++i)for(size_t j=i+1;j<visible.size();++j)
                if(visible[i]->getParentComponent()==visible[j]->getParentComponent())
                    expect(!visible[i]->getBounds().intersects(visible[j]->getBounds()),visible[i]->getName()+" / "+visible[j]->getName()+" disjoint");
            shot(tag+"-page-"+juce::String((int)page));
        }
        for(auto engine:{EngineMode::mouth,EngineMode::classic,EngineMode::original}) {
            p.setEngine(engine,false);e.refreshForTesting();e.showPageForTesting(ShiftyEditor::Page::voice);
            shot(tag+"-voice-engine-"+juce::String((int)engine));
        }
        p.setEngine(EngineMode::talk,false);e.showPageForTesting(ShiftyEditor::Page::motion,ShiftyEditor::MotionTab::envelope);shot(tag+"-env");
        e.showPageForTesting(ShiftyEditor::Page::motion,ShiftyEditor::MotionTab::yoi);shot(tag+"-yoi");
        e.showPageForTesting(ShiftyEditor::Page::presets);e.selectPresetFilterForTesting(1,{});
        expect(e.emptyPresetMessageForTesting()=="No saved presets yet. Use SAVE.","empty USER gives SAVE action");shot(tag+"-empty-user");
        auto* search=dynamic_cast<juce::TextEditor*>(named(e,"Search presets"));
        expect(search!=nullptr,"search field");if(search)search->setText("no such matching patch",false);
        e.selectPresetFilterForTesting(0,{});
        expect(e.emptyPresetMessageForTesting().contains("Clear the search"),"empty search explains recovery");shot(tag+"-empty-search");
        if(search)search->setText({},false);e.selectPresetFilterForTesting(0,{});
        e.showPageForTesting(ShiftyEditor::Page::sound);
        auto* info=dynamic_cast<juce::Button*>(named(e,"INFO"));
        expect(info && info->onClick,"INFO action");if(info && info->onClick)info->onClick();shot(tag+"-info-top");
        if(auto* page=named(e,"VFD Info Page")) {
            expect(page->getBounds()==e.getLocalBounds(),"INFO outside art transform");
            if(auto* overlay=dynamic_cast<vfd::InfoOverlay*>(page)) {
                overlay->scrollViewport().setViewPosition(0,10000);shot(tag+"-info-bottom");
            }
            expect(page->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)),"INFO Escape");
        }
    }
    e.setSize(650,849);p.setEngine(EngineMode::talk,false);e.showPageForTesting(ShiftyEditor::Page::sound);
    auto* shuffle=dynamic_cast<juce::Button*>(named(e,"Random preset"));
    const auto before=p.currentPresetName();if(shuffle && shuffle->onClick)shuffle->onClick();
    expect(p.currentPresetName()!=before,"main-page shuffle loads another saved preset");
    p.undo();expect(p.currentPresetName()==before,"shuffle is one undo step");
    // SAVE twice submits the typed name. Failure stays open; name and folder remain editable.
    e.beginPresetSaveForTesting();
    auto* name=dynamic_cast<juce::TextEditor*>(named(e,"Preset name"));
    auto* folder=dynamic_cast<juce::TextEditor*>(named(e,"Preset folder"));
    expect(name && folder,"save fields exist");
    if(name && folder) {
        name->setText("Typed and retained",false);folder->setText("../blocked",false);e.beginPresetSaveForTesting();
        expect(e.savingForTesting() && name->getText()=="Typed and retained" && folder->getText()=="../blocked","second SAVE retains failed typing");
        expect(!e.saveFlowForTesting().reason.empty(),"inline save failure reason");shot("save-failure");
        folder->setText("Bass",false);e.finishPresetSaveForTesting();expect(!e.savingForTesting(),"retry completes verified write");
        e.beginPresetSaveForTesting();expect(name->getText()=="Typed and retained","save identity after success");
        e.finishPresetSaveForTesting();expect(e.saveFlowForTesting().stage==vfd::ui::SaveStage::collision,"collision asks before replacement");
        juce::PopupMenu::dismissAllActiveMenus();
        e.chooseSaveCollisionForTesting(vfd::ui::CollisionChoice::copy);
        expect(p.currentPresetName()=="Typed and retained 2","copy saves under actual copy name");
    }
    e.showPageForTesting(ShiftyEditor::Page::sound);
    for(const auto& id:p.randomizableParameterIds())p.setParameterLocked(id,true);p.setParameterLocked(ShiftyProcessor::engineLockId,true);
    if(auto* b=dynamic_cast<juce::Button*>(named(e,"Randomize"))) {
        const auto n=p.currentPresetName();b->onClick();expect(p.currentPresetName()==n,"all locked NEW keeps old name");shot("all-locked-message");
    }
    for(const auto* title:{"Randomize","Locks","Undo","Redo","Preset dropdown","Random preset","Previous preset","Next preset","Save preset","SOUND"}) {
        auto* b=dynamic_cast<juce::Button*>(named(e,title));if(!b)continue;
        b->setState(juce::Button::buttonNormal);const auto normal=e.createComponentSnapshot(e.getLocalBounds());
        b->setState(juce::Button::buttonDown);const auto down=e.createComponentSnapshot(e.getLocalBounds());
        bool changed=false;
        for(int y=b->getY();y<b->getBottom();++y)for(int x=b->getX();x<b->getRight();++x)
            changed=changed || normal.getPixelAt(x,y)!=down.getPixelAt(x,y);
        expect(changed,juce::String(title)+" paints held state immediately");shot(juce::String("held-")+juce::String(title).replaceCharacter(' ','-'));
        b->setState(juce::Button::buttonNormal);
    }
    auto menu=e.presetMenuForTesting();expect(menu.getNumItems()>5,"native factory/USER/save/folder menu");
    auto* look=dynamic_cast<vfd::ui::MenuLookAndFeel*>(&e.getLookAndFeel());
    expect(look && juce::exactlyEqual(look->getPopupMenuFont().getHeight(),16.0f),"menu fixed 16px");
    for(int key:{juce::KeyPress::spaceKey,juce::KeyPress::returnKey,juce::KeyPress::tabKey})
        expect(!e.keyPressed(juce::KeyPress(key)),"host key passed on");
    // Long name ellipsis / full name and folder hover at every scale.
    p.setPresetName("An exceptionally long distinct preset name with a recognisable ending");e.refreshForTesting();
    auto* nameButton=dynamic_cast<juce::Button*>(named(e,"Preset menu"));
    expect(nameButton && nameButton->getTooltip().contains("recognisable ending"),"full long-name hover");shot("long-name");
    scratch.deleteRecursively();
    std::cout<<"Audit GUI: "<<checks<<" checks, "<<failures<<" failures.\n";return failures?1:0;
}
}
