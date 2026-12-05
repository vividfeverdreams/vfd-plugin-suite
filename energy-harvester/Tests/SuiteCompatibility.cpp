// Deliberately no GUI initialiser, editor, audio device, plug-in loader, or playback.
#include "EnergyHarvesterProcessor.h"
#include "Presets.h"
#include <iostream>
struct Head final : juce::AudioPlayHead {
    mutable int sample=0;
    juce::Optional<PositionInfo> getPosition() const override {PositionInfo p;p.setBpm(137);p.setPpqPosition(sample*137.0/(48000*60));p.setTimeInSamples(sample);p.setIsPlaying(true);return p;}
};
static juce::MemoryBlock values(EnergyHarvesterProcessor& p){juce::MemoryBlock b;for(auto* v:p.getParameters()){float x=v->getValue();b.append(&x,sizeof x);}return b;}
static juce::MemoryBlock render(EnergyHarvesterProcessor& p){
    Head head;p.setPlayHead(&head);p.setNonRealtime(true);p.setPlayConfigDetails(2,2,48000,128);p.prepareToPlay(48000,128);
    juce::MemoryBlock result;juce::AudioBuffer<float> b(2,128);juce::MidiBuffer midi;
    auto* gate=p.apvts.getParameter("harvest");
    for(int n=0;n<256;++n){if(n==4||n==220)gate->setValueNotifyingHost(0);if(n==12)gate->setValueNotifyingHost(1);
        for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)b.setSample(ch,i,float(.17*std::sin((n*128+i)*(.027+ch*.003))));
        p.processBlock(b,midi);for(int ch=0;ch<2;++ch)result.append(b.getReadPointer(ch),128*sizeof(float));head.sample+=128;}
    p.releaseResources();p.setPlayHead(nullptr);return result;
}
int main(int argc,char** argv){if(argc!=3)return 2;const bool capture=std::string(argv[1])=="--capture";juce::File root(argv[2]);
    setenv("ENERGY_HARVESTER_PRESET_ROOT",root.getChildFile("user-unused").getFullPathName().toRawUTF8(),1);
    if(capture){root.createDirectory();const int factories=int(energy::presets::factory().size());
        for(int n=0;n<factories+10;++n){EnergyHarvesterProcessor p;
            if(n<factories){const auto& f=energy::presets::factory()[size_t(n)];p.applyPreset(f.values,f.folder,f.name);}
            else {juce::Random r(20261117+n);for(auto* v:p.getParameters()){const float x=n==factories+8?(v->getDefaultValue()<.5f?.83f:.17f):r.nextFloat();v->setValueNotifyingHost(x);}
                if(n==factories+9)p.apvts.getParameter("latestSound")->setValueNotifyingHost(0);}
            juce::MemoryBlock state;p.getStateInformation(state);const auto stem=juce::String(n).paddedLeft('0',3);
            EnergyHarvesterProcessor recalled;recalled.setStateInformation(state.getData(),int(state.getSize()));auto params=values(recalled),audio=render(recalled);
            if(!root.getChildFile(stem+".state").replaceWithData(state.getData(),state.getSize())||!root.getChildFile(stem+".parameters").replaceWithData(params.getData(),params.getSize())||!root.getChildFile(stem+".audio").replaceWithData(audio.getData(),audio.getSize()))return 3;
        }
    }
    int total=0,failed=0;for(const auto& f:root.findChildFiles(juce::File::findFiles,false,"*.state")){juce::MemoryBlock s,v,a;f.loadFileAsData(s);f.withFileExtension("parameters").loadFileAsData(v);f.withFileExtension("audio").loadFileAsData(a);
        EnergyHarvesterProcessor p;p.setStateInformation(s.getData(),int(s.getSize()));const bool ok=values(p)==v&&render(p)==a;++total;if(!ok){++failed;std::cerr<<"FAIL "<<f.getFileName()<<'\n';}}
    std::cout<<"Compatibility: "<<total<<" states; "<<failed<<" failures (normalized parameter bytes and offline float audio bytes)\n";return failed||total==0?1:0;
}
