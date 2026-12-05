// Console only: never initialise JUCE GUI, open an editor, load a plug-in or audio device.
#include "Plugin/YoiBoiProcessor.h"
#include <iostream>
using Processor = yoiboi::YoiBoiProcessor;
struct FixtureHead final : juce::AudioPlayHead {
    int sample = 0; double rate = 48000;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo p; p.setBpm(137); p.setPpqPosition(sample / rate * 137 / 60);
        p.setTimeInSamples(sample); p.setIsPlaying(true); return p;
    }
};
static juce::MemoryBlock parameterBytes(Processor& p) {
    juce::MemoryBlock b; for(auto* parameter:p.getParameters()) { const auto v=parameter->getValue(); b.append(&v,sizeof v); } return b;
}
static juce::MemoryBlock renderFixture(Processor& p, double rate, int blockSize) {
    FixtureHead head; head.rate=rate; p.setPlayHead(&head); p.setNonRealtime(true);
    p.setPlayConfigDetails(0,2,rate,blockSize); p.prepareToPlay(rate,blockSize);
    juce::AudioBuffer<float> audio(2,blockSize); juce::MemoryBlock bytes;
    for(int block=0;block<128;++block) {
        audio.clear(); juce::MidiBuffer midi; head.sample=block*blockSize;
        if(block==0) midi.addEvent(juce::MidiMessage::noteOn(1,36,(juce::uint8)110),17);
        if(block==18) midi.addEvent(juce::MidiMessage::pitchWheel(1,9721),3);
        if(block==28) midi.addEvent(juce::MidiMessage::controllerEvent(1,1,89),9);
        if(block==35) midi.addEvent(juce::MidiMessage::channelPressureChange(1,73),0);
        if(block==46) midi.addEvent(juce::MidiMessage::noteOn(1,43,(juce::uint8)89),5);
        if(block==70) midi.addEvent(juce::MidiMessage::noteOff(1,36),1);
        if(block==90) midi.addEvent(juce::MidiMessage::allNotesOff(1),11);
        p.processBlock(audio,midi);
        for(int channel=0;channel<2;++channel) bytes.append(audio.getReadPointer(channel),size_t(blockSize)*sizeof(float));
    }
    p.releaseResources(); p.setPlayHead(nullptr); return bytes;
}
int main(int argc,char** argv) {
    if(argc!=3) return 2;
    const bool capture=std::string(argv[1])=="--capture";
    if(!capture && std::string(argv[1])!="--verify") return 2;
    const juce::File root{juce::String(argv[2])}; root.createDirectory();
    const auto make=[&] { return std::make_unique<Processor>(root.getChildFile("private-user")); };
    if(capture) {
        if(!root.findChildFiles(juce::File::findFiles,false,"*.state").isEmpty()) { std::cerr<<"Refusing to replace baseline fixtures\n"; return 2; }
        auto source=make(); auto callbacks=source->makeEditorCallbacks();
        for(int i=0;i<6;++i) callbacks.setLock(i,false);
        const auto bank=callbacks.listPresets(); int index=0, factories=0;
        auto save=[&](const juce::String& description) {
            const auto stem=juce::String(index++).paddedLeft('0',3);
            juce::MemoryBlock state; source->getStateInformation(state);
            if(!root.getChildFile(stem+".state").replaceWithData(state.getData(),state.getSize())) return false;
            auto p=make(); p->setStateInformation(state.getData(),int(state.getSize()));
            const auto parameters=parameterBytes(*p);
            if(!root.getChildFile(stem+".parameters").replaceWithData(parameters.getData(),parameters.getSize())) return false;
            for(const auto& setting : {std::pair{48000.0,128},std::pair{44100.0,257}}) {
                auto recalled=make(); recalled->setStateInformation(state.getData(),int(state.getSize()));
                const auto audio=renderFixture(*recalled,setting.first,setting.second);
                if(!root.getChildFile(stem+"-"+juce::String(int(setting.first))+".audio").replaceWithData(audio.getData(),audio.getSize())) return false;
            }
            return root.getChildFile(stem+".txt").replaceWithText(description);
        };
        for(const auto& preset:bank) if(!preset.recent&&!preset.user) { callbacks.loadPreset(preset.id); if(!save("Factory: "+preset.name))return 3; ++factories; }
        for(int n=0;n<20;++n) { callbacks.newYoi(); if(!save("NEW YOI roll "+juce::String(n+1)))return 3; }
        for(auto* parameter:source->getParameters()) parameter->setValueNotifyingHost(parameter->getDefaultValue()<.5f ? .83f : .17f);
        if(!save("Every parameter off default"))return 3;
        root.getChildFile("README.txt").replaceWithText("Captured before phase-2 source edits, YOI-BOI 0.3.0, 2026-11-17.\nFactory states: "+juce::String(factories)+"; NEW rolls: 20; all off default: 1.\nRaw normalized parameter float bytes; stereo float audio at 48000/128 and 44100/257; 128 MIDI blocks each.\nNever re-capture after changes. Verify only.\n");
    }
    int states=0,renders=0,failures=0;
    for(const auto& file:root.findChildFiles(juce::File::findFiles,false,"*.state")) {
        juce::MemoryBlock state,expected; file.loadFileAsData(state); file.withFileExtension("parameters").loadFileAsData(expected);
        auto p=make(); p->setStateInformation(state.getData(),int(state.getSize()));
        if(expected.isEmpty()||parameterBytes(*p)!=expected) { ++failures; std::cerr<<"Parameter mismatch: "<<file.getFileName()<<'\n'; }
        ++states;
        for(const auto& setting : {std::pair{48000.0,128},std::pair{44100.0,257}}) {
            auto recalled=make(); recalled->setStateInformation(state.getData(),int(state.getSize()));
            expected.reset();
            file.getSiblingFile(file.getFileNameWithoutExtension()+"-"+juce::String(int(setting.first))+".audio").loadFileAsData(expected);
            if(expected.isEmpty()||renderFixture(*recalled,setting.first,setting.second)!=expected) { ++failures; std::cerr<<"Audio mismatch: "<<file.getFileName()<<" @ "<<setting.first<<'\n'; }
            ++renders;
        }
    }
    std::cout<<"SuiteCompatibility: "<<states<<" states, "<<renders<<" bit-exact stereo renders, "<<failures<<" failures\n";
    return states<20||failures ? 1:0;
}
