#include "ThrowUpProcessor.h"
#include "BinaryData.h"
#include "Presets.h"
#include "UiValueReader.h"
#include "ValueEditClicks.h"
#include "PresetSaveBackend.h"
#include "PresetAutomationTests.h"
#include <iostream>
#include <vector>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace {
int checks = 0;
void require(bool ok, const char* message) { ++checks; if (!ok) throw std::runtime_error(message); }
juce::MemoryBlock parameters(ThrowUpProcessor& p) {
    juce::MemoryBlock b;
    for (auto* v : p.getParameters()) { const float n=v->getValue(); b.append(&n,sizeof(n)); }
    return b;
}
juce::MemoryBlock render(ThrowUpProcessor& p, bool bypass) {
    constexpr int length=32768;
    p.prepareToPlay(48000,512);
    juce::MemoryBlock output;
    juce::MidiBuffer midi;
    const int blocks[] { 1,7,64,511,127,256,13 };
    for(int pos=0,k=0;pos<length;) {
        const int n=std::min(blocks[k++%7],length-pos);
        juce::AudioBuffer<float> b(2,n);
        for(int ch=0;ch<2;++ch) for(int i=0;i<n;++i) {
            const double t=(pos+i)/48000.0;
            b.setSample(ch,i,pos+i<12000 ? float(.24*std::sin(t*1027.3)+.13*std::cos(t*(3701+ch*131))) : 0.f);
        }
        midi.clear();
        if(pos==0)midi.addEvent(juce::MidiMessage::noteOn(1,60,(juce::uint8)100),0);
        if(bypass)p.processBlockBypassed(b,midi);else p.processBlock(b,midi);
        for(int ch=0;ch<2;++ch)output.append(b.getReadPointer(ch),size_t(n)*sizeof(float));
        pos+=n;
    }
    p.releaseResources();
    return output;
}
void fixtures(const juce::File& dir, bool capture) {
    if(capture) {
        require(dir.findChildFiles(juce::File::findFiles,false,"*.state").isEmpty(),"refuse to overwrite captured reference states");
        require(dir.createDirectory().wasOk(),"fixture directory");
    }
    ThrowUpProcessor count;
    const int factory=count.getNumPrograms(), total=factory+21;
    juce::Random rng(0x17112026);
    for(int i=0;i<total;++i) {
        const auto stem=dir.getChildFile(juce::String(i).paddedLeft('0',3));
        juce::MemoryBlock state;
        if(capture) {
            ThrowUpProcessor source;
            if(i<factory) { source.loadFactoryPreset(i); source.apvts.getParameter("mix")->setValueNotifyingHost(.73f); }
            else for(auto* v:source.getParameters()) {
                auto* ranged=dynamic_cast<juce::RangedAudioParameter*>(v);
                float n=i==total-1 ? (v->getDefaultValue()<.5f ? .81f:.19f) : rng.nextFloat();
                if(ranged) n=ranged->convertTo0to1(ranged->convertFrom0to1(n));
                v->setValueNotifyingHost(n);
                if(i==total-1)require(v->getValue()!=v->getDefaultValue(),"every parameter off default");
            }
            source.getStateInformation(state);
            require(stem.withFileExtension("state").replaceWithData(state.getData(),state.getSize()),"write old state");
        } else require(stem.withFileExtension("state").loadFileAsData(state),"read original state");
        ThrowUpProcessor restored;
        restored.setStateInformation(state.getData(),int(state.getSize()));
        const auto values=parameters(restored);
        // Alternate normal/bypassed processing, retaining both current/original engines.
        const auto audio=render(restored,i>=factory && i%3==0);
        if(capture) {
            require(stem.withFileExtension("params").replaceWithData(values.getData(),values.getSize()),"write normalized parameters");
            require(stem.withFileExtension("f32").replaceWithData(audio.getData(),audio.getSize()),"write baseline audio");
        } else {
            juce::MemoryBlock expected;
            require(stem.withFileExtension("params").loadFileAsData(expected)&&expected==values,"normalized parameter bytes identical");
            expected.reset(); // JUCE loadFileAsData appends to an existing block.
            require(stem.withFileExtension("f32").loadFileAsData(expected),"read baseline audio");
            if(expected!=audio) {
                const auto* e=static_cast<const float*>(expected.getData());const auto* a=static_cast<const float*>(audio.getData());
                const auto samples=std::min(expected.getSize(),audio.getSize())/sizeof(float);
                size_t first=samples,diff=0;float worst=0;
                for(size_t j=0;j<samples;++j)if(std::memcmp(e+j,a+j,4)!=0){first=std::min(first,j);++diff;worst=std::max(worst,std::abs(e[j]-a[j]));}
                std::cerr<<"State "<<i<<" mismatches "<<diff<<", first "<<first<<", max delta "<<worst
                         <<", byte sizes "<<expected.getSize()<<"/"<<audio.getSize()<<'\n';
            }
            require(expected==audio,"offline sample bytes identical");
        }
    }
    std::cout<<(capture?"CAPTURED ":"VERIFIED ")<<total<<" states ("<<factory<<" factory, 20 seeded parameter rolls, 1 all-off-default), "<<total*65536LL<<" samples\n";
}
// Font measurement only: no editor, pixels, window, dispatch loop or device.
void typeMetrics() {
    const auto face=juce::Typeface::createSystemTypefaceFor(BinaryData::ChakraPetchSemiBold_ttf,BinaryData::ChakraPetchSemiBold_ttfSize);
    const auto titleFace=juce::Typeface::createSystemTypefaceFor(BinaryData::ChakraPetchBoldItalic_ttf,BinaryData::ChakraPetchBoldItalic_ttfSize);
    const auto font=[&](float height){return juce::Font(juce::FontOptions(face).withHeight(height));};
    require(font(25).getTypefaceName().contains("Chakra Petch"),"readouts use the embedded Chakra Petch family");
    // Golden BEFORE line widths, with the audit's native choice chevron retained.
    for(const auto& pair:std::vector<std::pair<juce::String,juce::String>>{
        {"MODE","Manual"},{"MODE","MIDI"},{"MODE","Auto-catch"},
        {"FEEL","Straight"},{"FEEL","Dotted"},{"FEEL","Triplet"},
        {"PRE SYNC","1/64"},{"SYNC","Off"},{"SWELL","2 bars"},
        {"PITCH","-12 st"},{"DUCK SRC","External"}}) {
        const auto width=juce::GlyphArrangement::getStringWidth(font(20),pair.first)
                        +juce::GlyphArrangement::getStringWidth(font(25),pair.second);
        if(width+6>204)std::cerr<<"Crowded choice: "<<pair.first<<" / "<<pair.second<<" width "<<width<<"\n";
        require(width+6<=204,"choice label and value clear each other and the menu chevron");
    }
    for(const auto* value:{"360 Hz","5.80 kHz","20.00 kHz","150%","-60.0 dB","+6.0 dB","999 ms","18.00 s"})
        require(juce::GlyphArrangement::getStringWidth(font(25),value)<=132,"complete number/unit fits BEFORE screen value width");
    for(const float zoom:{.8f,.9f,1.f,1.25f,1.5f}) {
        for(const auto* value:{"250.0 ms","1/2T","100%","18.00 s"})
            require(juce::GlyphArrangement::getStringWidth(font(29*660.0f/1030.0f*zoom),value)<=180*660.0f/1030.0f*zoom-1,
                    "plate values fit at every offered size and minimum host resize");
        require(juce::GlyphArrangement::getStringWidth(font(25*660.0f/1030.0f*zoom),"-18.0 dB")<=100*660.0f/1030.0f*zoom-1,
                "restored OUTPUT size fits its plate");
        const auto presetFont=juce::Font(juce::FontOptions(titleFace).withHeight(44*660.0f/1030.0f*.68f*zoom));
        require(juce::GlyphArrangement::getStringWidth(presetFont,"Pocket Slap *")<=(370-44)*660.0f/1030.0f*zoom-4,
                "original italic preset name and edit marker fit beside the dropdown");
    }
    std::cout<<"PASS headless Chakra Petch font metrics (no rendering)\n";
}
void logic(const juce::File& root) {
    using namespace vfd::ui;
    require(!root.exists(),"logic scratch directory must be new");
    {
        throwup::ui::ValueEditClicks clicks, otherInstance;
        require(clicks.canStartEditing(0),"a fresh editor permits value entry");
        clicks.dismissedByClick(41);
        for (const auto* callback : {"dismissal mouseDown cannot open a value field",
                                    "dismissal mouseUp cannot arm delayed value entry",
                                    "dismissal double-click cannot reopen another modal field",
                                    "dismissal timer cannot take the host keyboard"})
            require(!clicks.canStartEditing(41),callback);
        require(otherInstance.canStartEditing(41),"dismissal is scoped to its own plug-in editor");
        require(clicks.canStartEditing(42),"a subsequent deliberate click permits value entry");
        clicks.dismissedByClick(42);
        require(!clicks.canStartEditing(42),"a second dismissal also releases the keyboard");
        require(clicks.canStartEditing(43),"dismissal never permanently disables readout editing");
    }
    const auto parsed=[](const char* text,const char* unit,double value){ const auto n=throwup::ui::readValue(text,unit);require(n&&std::abs(*n-value)<.000001,"strict unit conversion"); };
    parsed("1.2 s","ms",1200);parsed("1.2 ms","ms",1.2);parsed("1200","ms",1200);
    parsed(" 1.2 S ","ms",1200);parsed("250 ms","s",.25);parsed("3.2 kHz","Hz",3200);
    parsed("-3.5 dB","dB",-3.5);parsed("33%","%",33);
    for(const auto* bad:{"","hello","1.2 seconds","1.2 s junk","nan","inf","1e999","1,2 s"})
        require(!throwup::ui::readValue(bad,"ms"),"invalid value rejected");
    ThrowUpProcessor p;
    for(const auto* id:{"throwAttack","throwRelease","duckRelease"}) {
        auto* param=p.apvts.getParameter(id);
        const auto n=throwup::ui::readValue("1.2 s",param->getLabel());
        param->setValueNotifyingHost(param->convertTo0to1(float(*n)));
        const float expected=std::min(1200.f,param->getNormalisableRange().end);
        require(std::abs(p.apvts.getRawParameterValue(id)->load()-expected)<.1f,"typed seconds converted before host range clamp");
    }
    FineDrag d;d.begin(0,.5);require(std::abs(d.drag(18,false,180)-.6)<1e-9,"normal sensitivity retained");
    require(std::abs(d.drag(18,true,180)-.6)<1e-9,"Shift at stationary pointer never jumps");
    require(std::abs(d.drag(36,true,180)-.61)<1e-9,"fine deltas are one tenth");
    require(std::abs(d.drag(36,false,180)-.61)<1e-9,"Shift release never jumps");
    d.drag(1000,false,180);require(d.drag(982,false,180)<1,"reversal responds at bound");
    require(wheelDelta(1,0,false)==0&&wheelDelta(0,1,false)==0,"knob wheels disabled");
    require(ThrowUpEditor::scaleFits(1.f,{0,0,684,879}),"SIZE fit uses actual rounded base size and 24 px margin");
    require(!ThrowUpEditor::scaleFits(1.f,{0,0,683,879}),"SIZE disables width beyond breathing room");
    require(juce::exactlyEqual(ThrowUpEditor::initialScale(1.25f,{0,0,200,200}),1.25f),"no fitting size preserves requested scale");
    require(juce::exactlyEqual(ThrowUpEditor::initialScale(1.5f,{0,0,1440,875}),.9f),"initial fit chooses supported smaller size");
    AudioActivity activity;IdlePolicy idle;activity.observe(0,false,1000);
    require(!idle.markersMoving(activity,1000),"silent callbacks do not wake markers");
    activity.observe(.2f,false,1000);require(idle.markersMoving(activity,1249)&&!idle.markersMoving(activity,1250),"markers park after 250 ms");
    activity.observe(0,true,2000);require(idle.markersMoving(activity,4000),"transport wakes display even in silence");
    activity.observe(0,false,4000);require(!idle.awake(activity,4000),"settled display sleeps");
    idle.userInput(4000);require(idle.awake(activity,5499)&&!idle.awake(activity,5500),"input wake expires after 1500 ms");
    require(idle.pollIntervalMs(true)==33&&idle.pollIntervalMs(false)==250,"visible wake and hidden polling intervals");
    p.prepareToPlay(48000,64);juce::MidiBuffer midi;juce::AudioBuffer<float> b(2,64);b.clear();
    p.processBlock(b,midi);require(p.audioActivity.seen.load()==0,"silent processor callbacks stay idle");
    b.setSample(0,2,.25f);p.processBlockBypassed(b,midi);require(p.audioActivity.seen.load()!=0,"bypass observes actual output activity");
    require(p.inputLevel.exchange(0)>=.25f&&p.outputLevel.exchange(0)>=.25f,"short peak retained until GUI read");
    p.releaseResources();
    ThrowUpProcessor::setUserPresetRootForTesting(root);
    require(root.createDirectory().wasOk(),"save test root");
    auto bytes=p.userPresetBytes("Original");auto backend=throwup::ui::saveBackend("Rooms",bytes);
    SaveFlow flow;flow.name="Favourite";flow.submit(backend);require(flow.stage==SaveStage::saved,"verified save completes");
    const auto first=ThrowUpProcessor::userPresetFile("Rooms","Favourite");
    const auto old=first.loadFileAsString();require(old.contains("THROW_UP_PRESET")&&old.contains("schemaVersion=\"2\""),"existing XML schema retained");
    auto identity=p.getUserPresetName();
    require(identity.isEmpty(),"file backend never announces identity early");
    SaveFlow duplicate;duplicate.name="Favourite";duplicate.submit(backend);
    require(duplicate.stage==SaveStage::collision&&SaveFlow::defaultCollisionChoice==CollisionChoice::copy,"duplicate defaults to copy");
    duplicate.choose(CollisionChoice::cancel,backend);require(duplicate.name=="Favourite"&&duplicate.nameBoxOpen(),"collision cancel retains typing");
    duplicate.submit(backend);duplicate.choose(CollisionChoice::copy,backend);
    require(duplicate.savedName=="Favourite 2"&&first.loadFileAsString()==old,"copy preserves original");
    const auto copied=juce::XmlDocument::parse(ThrowUpProcessor::userPresetFile("Rooms","Favourite 2"));
    require(copied&&copied->getStringAttribute("name")=="Favourite 2","copy stores its actual saved name");
    SaveFlow third;third.name="Favourite";third.submit(backend);third.choose(CollisionChoice::copy,backend);
    require(third.savedName=="Favourite 3","copies skip occupied numbers");
    auto changed=juce::XmlDocument::parse(bytes.toString());changed->setAttribute("test","replacement");
    juce::MemoryOutputStream changedStream;changed->writeTo(changedStream);
    auto replacement=throwup::ui::saveBackend("Rooms",changedStream.getMemoryBlock());
    SaveFlow replace;replace.name="Favourite";replace.submit(replacement);replace.choose(CollisionChoice::replace,replacement);
    require(first.loadFileAsString().contains("replacement"),"explicit Replace publishes selected bytes");
    const auto blocker=root.getChildFile("Blocked");require(blocker.replaceWithText("file"),"blocked-folder fixture");
    auto failedBackend=throwup::ui::saveBackend("Blocked",bytes);SaveFlow failed;failed.name="Keep my typing";failed.submit(failedBackend);
    require(failed.nameBoxOpen()&&failed.name=="Keep my typing"&&!failed.reason.empty(),"write failure retains name and reason");
    failed.submit(backend);require(failed.stage==SaveStage::saved,"retry succeeds with retained name");
    for(const auto* folder:{"../escape","/tmp","a/b",".."}) {
        auto invalid=throwup::ui::saveBackend(folder,bytes);SaveFlow invalidFlow;invalidFlow.name="Name";invalidFlow.submit(invalid);
        require(invalidFlow.nameBoxOpen()&&!invalidFlow.reason.empty(),"folder traversal rejected");
    }
    auto race=throwup::ui::saveBackend("Rooms",bytes);race.exists=[](const std::string&){return false;};
    SaveFlow raced;raced.name="Favourite";const auto before=first.loadFileAsString();raced.submit(race);
    require(raced.nameBoxOpen()&&first.loadFileAsString()==before,"race-to-create cannot overwrite");
    require(p.loadUserPreset(ThrowUpProcessor::userPresetFile("Rooms","Favourite 2")),"new files use original loader");
    auto beforeParams=parameters(p);require(root.getChildFile("Broken.throwup").replaceWithText("bad"),"corrupt file fixture");
    require(!p.loadUserPreset(root.getChildFile("Broken.throwup"))&&parameters(p)==beforeParams,"bad preset keeps sound");
    bool opened=false;require(showPresetFolder(root,[&](const juce::File&){opened=true;return false;}).failed()&&opened,"folder reveal failure is explained");
    ThrowUpProcessor::setUserPresetRootForTesting({});
    // Processor-only notification coverage: the historical helper also creates an editor.
    ThrowUpProcessor notificationProcessor;
    throwup::tests::PresetHostObserver host(notificationProcessor);
    for (int i=0;i<notificationProcessor.getNumPrograms();++i) {
        auto* mix=notificationProcessor.apvts.getParameter("mix");mix->setValueNotifyingHost(.6342f);host.clear();
        notificationProcessor.loadFactoryPreset(i);
        require(host.changes[0]==0&&host.begins[0]==0&&host.ends[0]==0&&host.program==0,"room loads keep THROW automation untouched");
        for(size_t k=0;k<host.changes.size();++k)require(host.changes[k]==host.begins[k]&&host.changes[k]==host.ends[k],"room edits retain paired gestures");
    }
    require(root.deleteRecursively(),"remove only test-owned scratch data");
}

}
int main(int argc,char** argv) {
    try {
        // No GUI initialiser, editor, audio device, plug-in scanner or dispatch loop.
        juce::MessageManager::getInstance();
        if(argc==3 && (juce::String(argv[1])=="--capture"||juce::String(argv[1])=="--verify"))
            fixtures(juce::File(juce::String::fromUTF8(argv[2])),juce::String(argv[1])=="--capture");
        else if(argc==3 && juce::String(argv[1])=="--logic") { typeMetrics(); logic(juce::File(juce::String::fromUTF8(argv[2]))); }
        else throw std::runtime_error("Use --capture/--verify <fixture directory>, or --logic <scratch directory>");
        std::cout<<"PASS "<<checks<<" checks\n";
        return 0;
    } catch(const std::exception& e) { std::cerr<<"FAIL "<<e.what()<<'\n';return 1; }
}
