#include "EnergyHarvesterEditor.h"
#include "Presets.h"
#include "Tests/HostKeysTest.h"
#include "UiTestModels.h"
#include "PresetTestModels.h"
#include <iostream>
#include <stdexcept>

int runEnergyHostKeys();

namespace {
juce::Component* named(juce::Component& parent,const char* name) {
    if(parent.getName()==name)return &parent;
    for(auto* child:parent.getChildren())if(auto* found=named(*child,name))return found;
    return nullptr;
}
void click(juce::ComponentPeer& peer,juce::Point<float> at) {
    const auto now=juce::Time::currentTimeMillis();
    peer.handleMouseEvent(juce::MouseInputSource::InputSourceType::mouse,at,juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),
                         juce::MouseInputSource::defaultPressure,juce::MouseInputSource::defaultOrientation,now);
    peer.handleMouseEvent(juce::MouseInputSource::InputSourceType::mouse,at,{},
                         juce::MouseInputSource::defaultPressure,juce::MouseInputSource::defaultOrientation,now+30);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
}
}

int runEnergyHostKeys() {
    energy::test::ScopedPresetRoot scratch;
    EnergyHarvesterProcessor processor;
    auto presets=energy::presets::factory();
    const auto load=[&](size_t index){const auto& p=presets[index];processor.applyPreset(p.values,p.folder,p.name);};
    load(0);
    auto* latest=processor.apvts.getParameter("latestSound");latest->setValueNotifyingHost(0);
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditorAndMakeActive());
    vfd::test::HostKeysProbe probe;
    // Read the title plate and validate its exact identity against the processor.
    // S-2's edited marker disappears when arrows reload the saved preset.
    probe.currentPreset=[&]{
        const auto [folder,name]=processor.presetLabel();
        const auto title=named(*editor,"PRESET")->getTitle();
        const auto identity=energy::test::presetIdentityFromTitle(title,folder,name);
        if(!identity)throw std::runtime_error("Displayed preset identity disagrees with the processor: "+title.toStdString());
        return *identity;
    };
    probe.blankSpot={25,425};
    for(const char* name:{"SPIN-UP TIME","FX AMOUNT","OUTPUT","PANNING"}){
        auto* control=named(*editor,name);
        probe.controlSpots.push_back(editor->getLocalPoint(control,juce::Point<int>(control->getWidth()/3,control->getHeight()/3)));
    }
    probe.openTextField=[&]() -> juce::TextEditor* {
        auto* output=named(*editor,"OUTPUT");
        for(auto* child:output->getChildren())if(auto* label=dynamic_cast<juce::Label*>(child)){
            auto* peer=editor->getPeer();
            click(*peer,peer->getComponent().getLocalPoint(label,label->getLocalBounds().getCentre()).toFloat());
            return label->getCurrentTextEditor();
        }
        return nullptr;
    };
    int failures=vfd::test::runHostKeys(*editor,probe,std::cout);
    if(juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()==nullptr)return failures;
    const auto expect=[&](bool ok,const std::string& text){std::cout<<(ok?"  ok   ":"  FAIL ")<<text<<'\n';if(!ok)++failures;};
    juce::Component holder;holder.setSize(editor->getWidth(),editor->getHeight());holder.addAndMakeVisible(*editor);
    holder.setTopLeftPosition(-6000,-6000);holder.addToDesktop(juce::ComponentPeer::windowIsTemporary);holder.setVisible(true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    auto* peer=holder.getPeer();
    if(peer==nullptr){expect(false,"EH-F1 extra checks open the editor");return failures;}
    click(*peer,probe.blankSpot.toFloat());
    const auto press=[&](int code,juce::ModifierKeys mods=juce::ModifierKeys()){return peer->handleKeyPress(juce::KeyPress(code,mods,0));};
    EnergyHarvesterProcessor expected;
    expected.apvts.getParameter("latestSound")->setValueNotifyingHost(0);
    const auto expectLoad=[&](size_t index){const auto& p=presets[index];expected.applyPreset(p.values,p.folder,p.name);};
    const auto matches=[&](size_t index){
        expectLoad(index);
        const auto difference=energy::test::presetRecallDifference(expected,processor);
        if(!difference.empty())std::cout<<"       "<<difference<<'\n';
        return difference.empty();
    };
    // Reproduce the reported failure deliberately: edit, open/close INFO, then
    // browse away and back. Assert key consumption, saved values AND the marker.
    load(0);expectLoad(0);static_cast<EnergyHarvesterEditor&>(*editor).previewTime(0);
    auto* output=processor.apvts.getParameter("outputDb");output->setValueNotifyingHost(.83f);
    expected.apvts.getParameter("outputDb")->setValueNotifyingHost(.83f);
    static_cast<EnergyHarvesterEditor&>(*editor).previewTime(0);
    const auto title="Preset: "+presets[0].folder+" / "+presets[0].name;
    expect(named(*editor,"PRESET")->getTitle()==title+" *","S-2 editing a preset shows the exact name and edited marker");
    auto* info=dynamic_cast<vfd::InfoOverlay*>(named(*editor,"VFD Info Page"));
    expect(info!=nullptr,"S-2 INFO exists for edited-preset arrow regression");
    if(info){
        info->open(nullptr);juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
        expect(press(juce::KeyPress::escapeKey)&&!info->isVisible()&&juce::Component::getCurrentlyFocusedComponent()==editor.get(),
               "S-2 closing INFO returns keyboard focus to the editor");
        const bool rightUsed=press(juce::KeyPress::rightKey);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(probe.settleMs);
        expect(rightUsed&&matches(1),"S-2 right arrow after INFO consumes the key and recalls the exact next preset values");
        const bool leftUsed=press(juce::KeyPress::leftKey);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(probe.settleMs);
        expect(leftUsed&&matches(0)&&named(*editor,"PRESET")->getTitle()==title,
               "S-2 left arrow after INFO recalls the exact saved preset and clears the edited marker");
    }
    const auto checkBank=[&](const std::string& scenario){
        for(const int key:{juce::KeyPress::rightKey,juce::KeyPress::downKey,juce::KeyPress::leftKey,juce::KeyPress::upKey}){
            const bool forward=key==juce::KeyPress::rightKey||key==juce::KeyPress::downKey;
            const char* arrow=key==juce::KeyPress::rightKey?"right":key==juce::KeyPress::downKey?"down":key==juce::KeyPress::leftKey?"left":"up";
            load(0);expectLoad(0);bool ordered=true;
            for(size_t i=1;i<=presets.size();++i){
                const auto index=forward?i%presets.size():(presets.size()-i)%presets.size();
                expectLoad(index);const bool used=press(key);
                const auto difference=energy::test::presetRecallDifference(expected,processor);
                if(!used||!difference.empty()){
                    const auto actual=processor.presetLabel();
                    std::cout<<"       "<<scenario<<" arrow="<<arrow<<" step="<<i<<" consumed="<<used
                        <<" expected preset='"<<presets[index].folder<<" / "<<presets[index].name
                        <<"'; actual preset='"<<actual.first<<" / "<<actual.second<<"'";
                    if(!difference.empty())std::cout<<"; "<<difference;
                    std::cout<<'\n';ordered=false;
                }
            }
            expect(ordered,std::string(forward?"EH-F1 forward arrow follows the full factory/user list and wraps":"EH-F1 backward arrow follows the full factory/user list and wraps")+" ("+scenario+", "+arrow+")");
        }
    };
    expect(energy::presets::userRoot()==scratch.root&&energy::presets::userPresets(scratch.root).empty(),"EH-F1 USER starts empty inside an isolated temporary root");
    checkBank("empty USER");
    auto values=processor.currentValues();values["outputDb"]=3.2f;
    juce::File written;
    for(const char* name:{"Alpha User","Zulu User"}){
        const auto result=energy::presets::save(scratch.root,"Host Keys",name,values,written);
        expect(result.wasOk(),"EH-F1 temporary USER fixture saved: "+std::string(name)+" ("+result.getErrorMessage().toStdString()+")");
    }
    const auto users=energy::presets::userPresets(scratch.root);
    expect(users.size()==2&&users[0].name=="Alpha User"&&users[1].name=="Zulu User","EH-F1 temporary USER list has the two expected saved names in order");
    presets.insert(presets.end(),users.begin(),users.end());
    checkBank("two saved USER presets");
    const auto before=processor.currentValues();const auto label=processor.presetLabel();bool modifiersPass=true;
    for(int mod:{juce::ModifierKeys::shiftModifier,juce::ModifierKeys::commandModifier,juce::ModifierKeys::altModifier,juce::ModifierKeys::ctrlModifier})
        for(int key:{juce::KeyPress::leftKey,juce::KeyPress::rightKey,juce::KeyPress::upKey,juce::KeyPress::downKey})
            modifiersPass=!press(key,juce::ModifierKeys(mod))&&modifiersPass;
    expect(modifiersPass&&processor.currentValues()==before&&processor.presetLabel()==label,"EH-F1 all 16 modified arrows reach the host without changing controls or presets");
    expect(!press(juce::KeyPress::escapeKey),"EH-F1 Escape reaches the host when nothing is being cancelled");
    expect(processor.apvts.getRawParameterValue("harvest")->load()<.5f&&latest->getValue()<.5f,"EH-F1 keyboard browsing leaves HARVEST and original Sound unchanged");
    holder.removeFromDesktop();holder.removeChildComponent(editor.get());
    std::cout<<"ENERGY HOST KEYS: "<<(failures==0?"ALL PASSED":"FAILED")<<'\n';
    return failures;
}
