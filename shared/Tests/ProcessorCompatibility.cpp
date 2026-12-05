// Offline only. No GUI initialiser/editor/device/host/plugin loading.
#if VFD_THROW_UP
#include "ThrowUpProcessor.h"
#include "Presets.h"
using Processor = ThrowUpProcessor;
#else
#include "Plugin/Processor.h"
#include "Params/Factory.h"
using Processor = corkscrew::CorkScrewProcessor;
#endif
#include <iostream>
struct Head : juce::AudioPlayHead {
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p;p.setBpm(120);p.setPpqPosition(0);p.setIsPlaying(true);return p; }
};
juce::MemoryBlock values(Processor& p){juce::MemoryBlock b;for(auto* v:p.getParameters()){auto x=v->getValue();b.append(&x,sizeof x);}return b;}
juce::MemoryBlock render(Processor& p){
    Head head;p.setPlayHead(&head);p.setNonRealtime(true);p.setPlayConfigDetails(2,2,48000,128);p.prepareToPlay(48000,128);
    juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;juce::MemoryBlock result;
    for(int block=0;block<32;++block){for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)audio.setSample(ch,i,float(.17*std::sin((block*128+i)*(.027+ch*.003))));
        p.processBlock(audio,midi);for(int ch=0;ch<2;++ch)result.append(audio.getReadPointer(ch),128*sizeof(float));}
    p.releaseResources();p.setPlayHead(nullptr);return result;
}
int main(int argc,char** argv){
    if(argc!=3)return 2;const bool capture=std::string(argv[1])=="--capture";const auto root=juce::File(argv[2]);root.createDirectory();
#if VFD_THROW_UP
    Processor::setUserPresetRootForTesting(root.getChildFile("user"));
    const auto make=[](){return std::make_unique<Processor>();};const int factories=int(throwup::factoryPresets().size());
#else
    const auto make=[&](){return std::make_unique<Processor>(root.getChildFile("user"));};const int factories=int(corkscrew::params::factoryPresets().size());
#endif
    int failures=0,total=0;
    if(capture){
        for(int n=0;n<factories+9;++n){auto p=make();
            if(n<factories){
#if VFD_THROW_UP
                p->loadFactoryPreset(n);
#else
                p->loadPreset("factory:"+juce::String(n));
#endif
            }else{juce::Random r(20261117+n);for(auto* v:p->getParameters()){float x=n==factories+8?(v->getDefaultValue()<.5f?.83f:.17f):r.nextFloat();v->setValueNotifyingHost(x);}}
            juce::MemoryBlock state;p->getStateInformation(state);const auto stem=juce::String(n);
            root.getChildFile(stem+".state").replaceWithData(state.getData(),state.getSize());
            auto recalled=make();recalled->setStateInformation(state.getData(),int(state.getSize()));auto parameters=values(*recalled),audio=render(*recalled);
            if(!root.getChildFile(stem+".parameters").replaceWithData(parameters.getData(),parameters.getSize())||!root.getChildFile(stem+".audio").replaceWithData(audio.getData(),audio.getSize()))return 3;
        }
    }
    for(const auto& f:root.findChildFiles(juce::File::findFiles,false,"*.state")){juce::MemoryBlock state,expectedValues,expectedAudio;f.loadFileAsData(state);
        auto p=make();p->setStateInformation(state.getData(),int(state.getSize()));f.withFileExtension("parameters").loadFileAsData(expectedValues);f.withFileExtension("audio").loadFileAsData(expectedAudio);
        const bool ok=values(*p)==expectedValues&&render(*p)==expectedAudio;++total;if(!ok){++failures;std::cerr<<"FAIL "<<f.getFileName()<<'\n';}}
    std::cout<<"ProcessorCompatibility: "<<total<<" states, "<<failures<<" failures (parameter bytes + audio bytes)\n";return failures||total==0?1:0;
}
