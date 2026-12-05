#include "Plugin/ShiftyProcessor.h"
#include <iostream>
#include <cstring>
#include "FeatureTests.h"
#include "SixZeroTests.h"
#include "VfdPresetFiles.h"

namespace {
struct Host final : juce::AudioPlayHead {
    int samples = 0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo p;
        p.setBpm(137.0); p.setIsPlaying(playing); p.setTimeInSamples(samples);
        p.setPpqPosition(samples / 48000.0 * 137.0 / 60.0);
        p.setPpqPositionOfLastBarStart(std::floor(samples / 48000.0 * 137.0 / 60.0 / 4.0) * 4.0);
        p.setTimeSignature(juce::AudioPlayHead::TimeSignature{4, 4});
        return p;
    }
};
juce::MemoryBlock parameterBytes(shifty::ShiftyProcessor& p) {
    juce::MemoryBlock out;
    for (auto* param : p.getParameters()) { float v = param->getValue(); out.append(&v, sizeof(v)); }
    const int engine = static_cast<int>(p.engineMode()); const bool low = p.classicLowLatency();
    out.append(&engine, sizeof(engine)); out.append(&low, sizeof(low));
    return out;
}
juce::MemoryBlock render(shifty::ShiftyProcessor& p) {
    Host host; p.setPlayHead(&host); p.setRateAndBufferSizeDetails(48000, 256); p.prepareToPlay(48000, 256);
    juce::MemoryBlock out; juce::MidiBuffer midi;
    // Harmonics, stereo, short hits, silence and a final tail exercise all sound engines/modulators.
    for (int block = 0; block < 128; ++block) {
        juce::AudioBuffer<float> audio(2, 256);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) {
            const int n = host.samples + i; const double t = n / 48000.0;
            const double gate = n % 12000 < 8500 ? 1.0 : 0.0;
            const double hit = n % 4000 < 24 ? 0.25 : 0.0;
            audio.setSample(c, i, static_cast<float>(gate * (0.21 * std::sin(t * 345.575 + c * .03)
                + .11 * std::sin(t * 691.15 + 2.8 * std::sin(t * 345.575))
                + .06 * std::sin(t * 2764.6 + c * .4)) + hit));
        }
        p.processBlock(audio, midi);
        for (int c = 0; c < 2; ++c) out.append(audio.getReadPointer(c), 256 * sizeof(float));
        host.samples += 256;
    }
    p.releaseResources(); p.setPlayHead(nullptr); return out;
}
bool write(const juce::File& f, const juce::MemoryBlock& b) { return f.replaceWithData(b.getData(), b.getSize()); }
int fixtures(bool capture, const juce::File& dir) {
    if (capture && (dir.getChildFile("manifest.txt").exists() || dir.createDirectory().failed())) {
        std::cerr << "Refusing to replace baseline fixtures.\n"; return 2;
    }
    juce::StringArray names;
    if (capture) {
        const int factories = static_cast<int>(shifty::ShiftyProcessor::factoryPresets().size());
        for (int i = 0; i < factories + 25 + 4; ++i) {
            shifty::ShiftyProcessor p;
            if (i < factories) {
                // Capture each factory in full, including normally locked output/bypass.
                for (const auto& id : p.randomizableParameterIds()) p.setParameterLocked(id, false);
                p.loadFactoryPreset(i);
            } else if (i < factories + 24) p.randomizeParameters();
            else if (i == factories + 24) {
                for (auto* param : p.getParameters()) {
                    const float d = param->getDefaultValue();
                    param->setValueNotifyingHost(d < .5f ? .81f : .19f);
                }
            } else p.setEngine(static_cast<shifty::EngineMode>(i - factories - 25), false);
            const auto name = juce::String(i).paddedLeft('0', 3);
            juce::MemoryBlock state; p.getStateInformation(state);
            // Baseline is the recalled state, exactly the path future versions must preserve.
            shifty::ShiftyProcessor recalled; recalled.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
            if (!write(dir.getChildFile(name + ".state"), state)
                || !write(dir.getChildFile(name + ".params"), parameterBytes(recalled))
                || !write(dir.getChildFile(name + ".audio"), render(recalled))) return 1;
            names.add(name);
        }
        if (!dir.getChildFile("manifest.txt").replaceWithText(names.joinIntoString("\n") + "\n")) return 1;
    } else names.addLines(dir.getChildFile("manifest.txt").loadFileAsString());
    names.removeEmptyStrings();
    if (names.size() < 20) return 1;
    int checked = 0;
    for (const auto& name : names) {
        juce::MemoryBlock state, params, audio;
        if (!dir.getChildFile(name + ".state").loadFileAsData(state)
            || !dir.getChildFile(name + ".params").loadFileAsData(params)
            || !dir.getChildFile(name + ".audio").loadFileAsData(audio)) return 1;
        shifty::ShiftyProcessor p; p.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        if (parameterBytes(p) != params || render(p) != audio) { std::cerr << "FAIL fixture " << name << '\n'; return 1; }
        ++checked;
    }
    std::cout << "PASS " << checked << " state blobs: exact parameter/engine values and bit-identical stereo audio (32768 frames each).\n";
    return 0;
}
int logic(const juce::File& scratch) {
    int count=0,failures=0;
    const auto check=[&](bool ok,const char* message){++count;if(!ok){++failures;std::cerr<<"FAIL "<<message<<'\n';}};
    scratch.createDirectory();
    shifty::ShiftyProcessor p;p.setUserDataRootForTesting(scratch);
    const auto beforeName=p.currentPresetName();
    const auto expected=p.userPresetBytes("Glass", "Bass");
    check(p.currentPresetName()==beforeName,"serializing a candidate does not rename live sound");
    check(p.saveUserPreset("Glass","Bass").wasOk(),"verified save succeeds");
    juce::MemoryBlock saved;p.userPresetFile("Glass","Bass").loadFileAsData(saved);
    check(saved==expected,"file contains exact existing schema bytes with candidate metadata");
    const auto name=p.currentPresetName();
    check(p.saveUserPreset("Glass","Bass").failed(),"default save cannot overwrite");
    check(p.currentPresetName()==name,"collision leaves current identity intact");
    const auto blocked=p.userPresetDirectory().getChildFile("Blocked");blocked.replaceWithText("folder is a file");
    check(p.saveUserPreset("Lost","Blocked").failed(),"folder-as-file fails");
    check(p.currentPresetName()==name,"failed write never renames the sound");
    auto backend=vfd::ui::presetFileBackend([&](const juce::String& n){return p.userPresetFile(n,"Bass");},
        [&](const juce::String& n){return p.userPresetBytes(n,"Bass");});
    vfd::ui::SaveFlow flow;flow.name="Glass";flow.submit(backend);
    check(flow.stage==vfd::ui::SaveStage::collision && flow.nameBoxOpen(),"duplicate remains open");
    flow.choose(vfd::ui::CollisionChoice::cancel,backend);
    check(flow.stage==vfd::ui::SaveStage::editing && flow.name=="Glass","collision cancel retains typing");
    flow.submit(backend);flow.choose(vfd::ui::CollisionChoice::copy,backend);
    check(flow.stage==vfd::ui::SaveStage::saved && flow.savedName=="Glass 2","default copy starts at 2");
    juce::MemoryBlock copy;p.userPresetFile("Glass 2","Bass").loadFileAsData(copy);
    check(copy==p.userPresetBytes("Glass 2","Bass"),"copy metadata uses actual candidate name");
    vfd::ui::SaveFlow numbered;numbered.name="Glass";numbered.submit(backend);numbered.choose(vfd::ui::CollisionChoice::copy,backend);
    check(numbered.savedName=="Glass 3","copy skips occupied numbers");
    p.parameters().getParameter("shift")->setValueNotifyingHost(.75f);
    vfd::ui::SaveFlow replace;replace.name="Glass";replace.submit(backend);replace.choose(vfd::ui::CollisionChoice::replace,backend);
    saved.reset();p.userPresetFile("Glass","Bass").loadFileAsData(saved);
    check(replace.stage==vfd::ui::SaveStage::saved && saved==p.userPresetBytes("Glass","Bass"),"only explicit Replace overwrites");
    vfd::ui::SaveFlow failure;failure.name="Retain this";
    const vfd::ui::SaveBackend denied{[](const std::string&){return false;},[](const std::string&,bool){return vfd::ui::WriteResult{false,"Blocked folder"};}};
    failure.submit(denied);check(failure.nameBoxOpen() && failure.name=="Retain this" && !failure.reason.empty(),"failed save keeps typing and reason");
    failure.submit(backend);check(failure.stage==vfd::ui::SaveStage::saved,"retry succeeds without resetting name");
    vfd::ui::SaveFlow empty;empty.name=" ";empty.submit(backend);check(empty.nameBoxOpen() && !empty.reason.empty(),"empty name stays open");
    const auto raceFile=p.userPresetFile("Race","Bass");
    const juce::MemoryBlock other("other writer",12);
    const vfd::ui::SaveBackend race{
        [&](const std::string&){write(raceFile,other);return false;},
        [&](const std::string&,bool replaceFile){return vfd::ui::writePresetVerified(raceFile,p.userPresetBytes("Race","Bass"),replaceFile);}};
    vfd::ui::SaveFlow competing;competing.name="Race";competing.submit(race);
    juce::MemoryBlock raced;raceFile.loadFileAsData(raced);
    check(competing.nameBoxOpen() && !competing.reason.empty(),"racing file creation retains naming and error");
    check(raced==other,"racing new file is never overwritten");
    shifty::ShiftyProcessor copied;copied.setUserDataRootForTesting(scratch);
    for(const auto& id:copied.randomizableParameterIds())copied.setParameterLocked(id,false);
    copied.setParameterLocked(shifty::ShiftyProcessor::engineLockId,false);
    check(copied.loadUserPreset(p.userPresetFile("Glass 2","Bass")) && copied.currentPresetName()=="Glass 2","saved-copy schema loads through the unchanged user loader");
    const auto show=vfd::ui::showPresetFolder(p.userPresetDirectory(),[](const juce::File&){return false;});
    check(show.failed() && show.getErrorMessage().contains(p.userPresetDirectory().getFullPathName()),"folder failure explains full path");
    vfd::ui::FineDrag drag;drag.begin(100,.5);const auto normal=drag.drag(125,false,250);
    check(std::abs(normal-.6)<1e-12,"normal drag sensitivity retained");
    check(drag.drag(125,true,250)==normal,"Shift at stationary pointer does not jump");
    check(std::abs(drag.drag(150,true,250)-.61)<1e-12,"Shift is exactly ten times finer");
    check(std::abs(drag.drag(150,false,250)-.61)<1e-12,"releasing Shift at stationary pointer does not jump");
    drag.drag(5000,false,250);check(std::abs(drag.drag(4975,false,250)-.9)<1e-12,"clamp keeps pointer anchor current");
    check(vfd::ui::wheelDelta(.6,.2,false)==0,"knob wheel and horizontal swipes are disabled");
    vfd::ui::AudioActivity activity;vfd::ui::IdlePolicy idle;
    activity.observe(0,false,10);activity.observe(0,false,10000);
    check(!idle.markersMoving(activity,10000) && !idle.awake(activity,10000),"silent callbacks never wake visuals");
    activity.observe(.1f,false,10000);check(idle.markersMoving(activity,10249) && !idle.markersMoving(activity,10250),"marker parks at exactly 250 ms");
    idle.userInput(11000);check(idle.awake(activity,12499) && !idle.awake(activity,12500),"input wake expires at 1500 ms");
    activity.observe(0,true,20000);check(idle.markersMoving(activity,20000),"transport alone keeps real phase visible");
    check(idle.pollIntervalMs(true)==33 && idle.pollIntervalMs(false)==250,"visible and hidden poll policy");
    shifty::ShiftyProcessor meter;Host host;host.playing=false;meter.setPlayHead(&host);
    meter.parameters().getParameter("bypass")->setValueNotifyingHost(1);
    meter.parameters().getParameter("motionEnable")->setValueNotifyingHost(1);
    meter.parameters().getParameter("motionSync")->setValueNotifyingHost(0);
    meter.setRateAndBufferSizeDetails(48000,256);meter.prepareToPlay(48000,256);
    juce::AudioBuffer<float> audio(2,256);juce::MidiBuffer midi;audio.clear();
    const auto initial=meter.display().lfoPhase;
    for(int i=0;i<60;++i)meter.processBlock(audio,midi);
    check(!idle.markersMoving(meter.displayActivity(),vfd::ui::monotonicMs()),"actual silent processing stays asleep");
    check(meter.display().lfoPhase!=initial,"DSP LFO still advances through parked silent display");
    audio.setSample(0,0,.8f);meter.processBlock(audio,midi);audio.clear();meter.processBlock(audio,midi);
    check(meter.outputPeak(0)==0 && meter.consumeOutputPeak(0)>=.79f,"short peak survives subsequent silent block");
    check(meter.consumeOutputPeak(0)==0,"peak consumes once");
    meter.releaseResources();meter.setPlayHead(nullptr);
    shifty::ShiftyProcessor rolls;const auto old=parameterBytes(rolls);const auto oldName=rolls.currentPresetName();
    for(const auto& id:rolls.randomizableParameterIds())rolls.setParameterLocked(id,true);
    rolls.setParameterLocked(shifty::ShiftyProcessor::engineLockId,true);rolls.randomizeParameters();
    check(parameterBytes(rolls)==old && rolls.currentPresetName()==oldName && !rolls.canUndo(),"all-locked NEW preserves identity and undo stack");
    rolls.setParameterLocked("shift",false);rolls.randomizeParameters();const auto n=rolls.currentPresetName();rolls.randomizeParameters();
    check(n!=rolls.currentPresetName() && n.startsWith(juce::String::fromUTF8("NEW · ")),"NEW has fresh independent names");
    scratch.deleteRecursively();
    std::cout<<"Audit logic: "<<count<<" checks, "<<failures<<" failures.\n";return failures?1:0;
}

}
int main(int argc, char** argv) {
    if(argc==2 && std::strcmp(argv[1],"--regression")==0) {
        const int first=shifty::tests::runFeatureTests();const int second=shifty::tests::runSixZeroTests();return first || second;
    }
    if(argc==3 && std::strcmp(argv[1],"--logic")==0)return logic(juce::File(argv[2]));
    if (argc == 3 && (std::strcmp(argv[1], "--capture") == 0 || std::strcmp(argv[1], "--verify") == 0))
        return fixtures(std::strcmp(argv[1], "--capture") == 0, juce::File(argv[2]));
    std::cerr << "Use --capture ABSOLUTE_FIXTURE_DIR or --verify ABSOLUTE_FIXTURE_DIR\n"; return 2;
}
