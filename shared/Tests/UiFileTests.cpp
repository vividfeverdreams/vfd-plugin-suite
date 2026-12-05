#include "VfdPresetFiles.h"
#include <iostream>
#include <thread>
#include <atomic>
int main(){
    int checks=0, failures=0;
    auto check=[&](bool ok,const char* s){++checks;if(!ok){++failures;std::cerr<<"FAIL "<<s<<'\n';}};
    auto root=juce::File(VFD_SHARED_TEST_DIR).getChildFile("Results/file-fixtures");root.createDirectory();
    const juce::MemoryBlock old("original\0bytes",14), next("new\0preset\xff",11);
    auto target=root.getChildFile("Exact.preset");target.deleteFile();
    check(vfd::ui::writePresetVerified(target,old,false).ok,"first verified write");
    check(!vfd::ui::writePresetVerified(target,next,false).ok,"no implicit overwrite");
    juce::MemoryBlock data;data.reset();target.loadFileAsData(data);check(data==old,"existing bytes intact");
    check(vfd::ui::writePresetVerified(target,next,true).ok,"explicit replacement");data.reset();target.loadFileAsData(data);check(data==next,"binary bytes exact including NUL");
    check(!vfd::ui::writePresetVerified(target,{},true).ok,"serialization failure");data.reset();target.loadFileAsData(data);check(data==next,"serialization failure preserves file");
    auto blocked=root.getChildFile("Blocked");blocked.replaceWithText("file");
    check(!vfd::ui::writePresetVerified(blocked.getChildFile("Child.preset"),next,false).ok,"bad folder fails");
    auto race=root.getChildFile("Race.preset");race.deleteFile();
    std::atomic<int> winners{0};
    std::thread first([&]{if(vfd::ui::writePresetVerified(race,old,false).ok)++winners;});
    std::thread second([&]{if(vfd::ui::writePresetVerified(race,next,false).ok)++winners;});
    first.join();second.join();data.reset();race.loadFileAsData(data);
    check(winners.load()==1&&(data==old||data==next),"concurrent save never replaces winner");
    auto backend=vfd::ui::presetFileBackend([&](const juce::String& n){return root.getChildFile(n+".preset");},[&](const juce::String&){return old;});
    root.getChildFile("Exact 2.preset").deleteFile();vfd::ui::SaveFlow flow;flow.name="Exact";flow.submit(backend);flow.choose(vfd::ui::CollisionChoice::copy,backend);
    check(flow.savedName=="Exact 2","real numbered file");data.reset();root.getChildFile("Exact 2.preset").loadFileAsData(data);check(data==old,"real copy readback");
    auto noOpen=vfd::ui::showPresetFolder(root,[](const juce::File&){return false;});check(noOpen.failed()&&noOpen.getErrorMessage().contains(root.getFullPathName()),"opener failure includes path");
    bool opened=false;auto noFolder=vfd::ui::showPresetFolder(blocked.getChildFile("folder"),[&](const juce::File&){opened=true;return true;});check(noFolder.failed()&&!opened,"folder failure never invokes opener");
    check(vfd::ui::showPresetFolder(root,[](const juce::File&){return true;}).wasOk(),"folder success");
    std::cout<<"UiFileTests: "<<checks<<" checks, "<<failures<<" failures\n";return failures?1:0;
}
