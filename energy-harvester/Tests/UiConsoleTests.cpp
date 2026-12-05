// Console/processor/logic only. No GUI initialiser, fonts, editor, device or playback.
#include "EnergyHarvesterProcessor.h"
#include "Presets.h"
#include "Ui/HarvestLights.h"
#include "Ui/PresetRowLayout.h"
#include "UiAuditResults.h"
#include "UiTestModels.h"
#include "PresetTestModels.h"
#include <iostream>
#include <sstream>
#include <stdexcept>
static int checks=0;
static void check(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
int main(){try{
    energy::test::ScopedPresetRoot scratch;
    using namespace vfd::ui;
    check(energy::presets::userRoot()==scratch.root&&scratch.root.isDirectory()
          &&energy::presets::userPresets(scratch.root).empty(),"console tests start with an empty temporary USER root");
    {const auto outerRoot=energy::presets::userRoot();juce::File innerRoot;
        {energy::test::ScopedPresetRoot inner;innerRoot=inner.root;
            check(innerRoot!=outerRoot&&energy::presets::userRoot()==innerRoot,"nested test roots are unique and redirect USER before processor construction");}
        check(energy::presets::userRoot()==outerRoot&&!innerRoot.exists(),"temporary USER cleanup restores the prior override without accessing it");
    }
    {auto bank=energy::presets::factory();EnergyHarvesterProcessor defaults;
        auto values=defaults.currentValues();values["outputDb"]=3.2f;juce::File written;
        check(energy::presets::save(scratch.root,"Host Keys","User Preset",values,written).wasOk(),"round-2 USER fixture is saved only inside the temporary root");
        const auto users=energy::presets::userPresets(scratch.root);
        check(users.size()==1&&users.front().name=="User Preset","round-2 bank appends exactly one temporary USER preset");
        bank.insert(bank.end(),users.begin(),users.end());
        for(int direction:{1,-1}){
            EnergyHarvesterProcessor actual,expected;
            for(auto* processor:{&actual,&expected}){
                processor->apvts.getParameter("latestSound")->setValueNotifyingHost(0);
                processor->applyPreset(bank[0].values,bank[0].folder,bank[0].name);
            }
            int oldMismatches=0;
            for(size_t step=1;step<=bank.size();++step){
                const auto index=direction>0?step%bank.size():(bank.size()-step)%bank.size();const auto& preset=bank[index];
                actual.applyPreset(preset.values,preset.folder,preset.name);
                expected.applyPreset(preset.values,preset.folder,preset.name);
                check(actual.presetLabel()==std::make_pair(preset.folder,preset.name),"full-bank replay retains exact factory/USER names through both wrap directions");
                check(energy::test::presetRecallDifference(expected,actual).empty(),"processor reference compares every recalled control exactly without a numeric tolerance");
                for(const auto& [id,value]:actual.currentValues()){
                    if(id=="latestSound")continue;
                    auto* parameter=actual.apvts.getParameter(id);const auto found=preset.values.find(id);
                    const auto normalised=found==preset.values.end()?parameter->getDefaultValue():parameter->convertTo0to1(parameter->getNormalisableRange().snapToLegalValue(found->second));
                    const auto oldExpected=parameter->convertFrom0to1(normalised);
                    if(value!=oldExpected){
                        ++oldMismatches;
                        check((id=="filterStart"&&(preset.name=="Reactor Power-Up"||preset.name=="Resonant Climb"))
                              ||(id=="spinUpMs"&&preset.name=="Sub Punch"),"old oracle failures are the three logarithmic-range round trips, not wrong preset names");
                        std::cout<<"Round-2 oracle reproduction: direction="<<direction<<" preset='"<<preset.folder<<" / "<<preset.name
                            <<"' "<<id<<std::setprecision(10)<<" old expected="<<oldExpected<<" actual="<<value<<'\n';
                    }
                }
            }
            check(oldMismatches==3,"round-2 exact-value calculation reproduces all three false mismatches in each direction");
            actual.setPresetLabel("Wrong Folder","Wrong Preset");
            auto difference=energy::test::presetRecallDifference(expected,actual);
            check(difference.find("expected preset='Tape Starts / Classic Spin-Up'")!=std::string::npos
                  &&difference.find("actual preset='Wrong Folder / Wrong Preset'")!=std::string::npos,"failure diagnostics show both expected and actual folder/preset names");
            actual.setPresetLabel(bank[0].folder,bank[0].name);actual.apvts.getParameter("outputDb")->setValueNotifyingHost(.83f);
            difference=energy::test::presetRecallDifference(expected,actual);
            check(difference.find("outputDb expected=")!=std::string::npos&&difference.find("actual=")!=std::string::npos,"same-name value mismatches still fail and identify the parameter's exact expected/actual values");
        }
        check(scratch.root.deleteRecursively()&&scratch.root.createDirectory().wasOk(),"round-2 reproduction clears only its temporary fixture before existing file tests");
    }
    const juce::String identity="Preset: Tape Starts / Classic Spin-Up";
    check(energy::test::presetIdentityFromTitle(identity,"Tape Starts","Classic Spin-Up")==identity,"host-key probe keeps the exact displayed folder and name");
    check(energy::test::presetIdentityFromTitle(identity+" *","Tape Starts","Classic Spin-Up")==identity,"host-key round trip compares saved identity independently of the edited marker");
    for(const auto& wrong:{identity+" **",identity+"*",identity+" extra",juce::String("Preset: Rewinds / Classic Spin-Up"),juce::String("Preset: Tape Starts / Reel-to-Reel")})
        check(!energy::test::presetIdentityFromTitle(wrong,"Tape Starts","Classic Spin-Up"),"host-key probe rejects every other title instead of accepting any changed name");
    check(energy::test::presetIdentityFromTitle("Preset: USER/Stars / My *","USER/Stars","My *")=="Preset: USER/Stars / My *","literal asterisk in a saved name is retained");
    check(energy::test::presetIdentityFromTitle("Preset: USER/Stars / My * *","USER/Stars","My *")=="Preset: USER/Stars / My *","edited marker after a literal asterisk is unambiguous");
    const juce::Rectangle<int> reference{0,0,380,180};
    for(const juce::Rectangle<int> available: {juce::Rectangle<int>{40,28,1024,720},{-1920,40,1920,1040},{120,-1080,1920,1040}}){
        const auto points=energy::test::tooltipProbePoints(available);
        check(points.front()==available.getCentre()&&points[1]==available.getTopLeft()&&points.back()==available.getBottomRight().translated(-1,-1),"tooltip probes include screen centre and exact inside corners");
        for(const auto point:points){
            check(available.contains(point),"tooltip probe uses the screen coordinate origin including negative monitors");
            const auto placed=reference.withPosition(point.x+12,point.y+18).constrainedWithin(available);
            check(energy::test::tooltipPlacementReadable(placed,reference,available),"full-width wrapped tooltip fits every edge without changing its extent");
            check(!energy::test::tooltipPlacementReadable(placed.withWidth(379),reference,available),"tooltip check rejects shrinking or clipping a laid-out tip");
        }
        check(!energy::test::tooltipPlacementReadable(reference.withPosition(available.getRight()-10,available.getY()),reference,available),"tooltip check rejects screen-edge overflow");
        check(!energy::test::tooltipPlacementReadable(reference.withPosition(available.getX(),available.getY()).withHeight(179),reference,available),"tooltip check rejects lost text height");
    }
    check(!energy::test::tooltipPlacementReadable({0,0,381,180},{0,0,381,180},{0,0,1024,720}),"tooltip check enforces 360 px text wrap plus 20 px padding");
    check(!energy::test::tooltipPlacementReadable({0,0,0,0},{0,0,0,0},{0,0,1024,720}),"tooltip check rejects empty bounds");
    {EnergyHarvesterProcessor recalled;const auto factory=energy::presets::factory();
        const auto load=[&](size_t index){const auto& preset=factory[index];recalled.applyPreset(preset.values,preset.folder,preset.name);};
        load(0);const auto saved=recalled.currentValues();recalled.apvts.getParameter("outputDb")->setValueNotifyingHost(.83f);
        check(recalled.currentValues()!=saved,"reproduction starts with a genuinely edited saved preset");
        load(1);check(recalled.presetLabel()==std::make_pair(factory[1].folder,factory[1].name),"browsing away loads the next exact identity");
        load(0);check(recalled.currentValues()==saved&&recalled.presetLabel()==std::make_pair(factory[0].folder,factory[0].name),"browsing back recalls exact saved values, so the edited marker must clear");
    }
    // Match the editor's actual width rounding, crop and canvas transform.
    const auto row=energy::ui::presetRowLayout(energy::ui::presetPlate);
    check(row.name.getX()==148&&row.name.getY()+energy::ui::presetArtTop==58&&energy::ui::presetArtHeight==16,
          "preset name returns to the original title-plate origin and painted strip height");
    check(row.name.getY()>=26+27&&row.name.getBottom()<=88-8,
          "preset hit cells clear both the restored wordmark and the display bezel");
    for(int scale:{90,100,125,150}){
        const auto transform=juce::AffineTransform::translation(-21,-7).scaled(float(518*scale/100)/518);
        std::vector<juce::Rectangle<int>> targets;
        for(auto bounds:{row.name,row.dropdown,row.shuffle,row.previous,row.next,row.save}){
            const auto target=bounds.toFloat().transformedBy(transform).getSmallestIntegerContainer();
            const int minimum=scale==90?24:27*scale/100;
            check(target.getWidth()>=minimum&&target.getHeight()>=minimum,"preset target minimum at every supported zoom");
            for(auto previous:targets)check(!target.intersects(previous),"preset targets stay disjoint after fractional-zoom enclosure");
            targets.push_back(target);
        }
        check(targets[0].getRight()<targets[1].getX(),"preset name ends before the menu key at every supported zoom");
        const auto safe=energy::ui::screenSafe.toFloat().transformedBy(transform);
        const auto status=energy::ui::statusBounds.toFloat().transformedBy(transform);
        const auto caption=energy::ui::captionBounds.toFloat().transformedBy(transform);
        check(safe.contains(status)&&safe.contains(caption)&&!status.intersects(caption),"status and caption retain their glass margins without colliding");
        std::vector<juce::Rectangle<int>> tabs;
        for(int i=0;i<4;++i){
            const auto hit=energy::ui::tabHitBounds(i);
            const auto art=energy::ui::tabArtBounds.translated(hit.getX(),hit.getY()).toFloat().transformedBy(transform);
            check(safe.contains(art)&&!art.intersects(status)&&!art.intersects(caption),"four small tab caps clear the status and caption");
            const auto target=hit.toFloat().transformedBy(transform).getSmallestIntegerContainer();
            for(auto previous:tabs)check(!target.intersects(previous),"tab targets stay disjoint at fractional zoom");
            tabs.push_back(target);
        }
        for(int i=0;i<5;++i){
            const auto key=energy::ui::screenKeyBounds(i).toFloat().transformedBy(transform);
            check(safe.contains(key)&&!key.intersects(caption),"FX and MODE keys stay inset and below the caption");
            if(i>0)check(key.getX()>energy::ui::screenKeyBounds(i-1).toFloat().transformedBy(transform).getRight(),"original FX key gaps survive every zoom");
        }
        check(energy::ui::setupViewBounds.getHeight()%27==0,"setup viewport shows complete original-pitch rows at either scroll end");
    }
    std::ostringstream auditLog;UiAuditResults audit(auditLog);audit.context="first";audit.check(false,"failure one");audit.check(true,"later check");audit.context="last";audit.check(false,"failure two");
    check(audit.finish()==1&&audit.checks==3&&audit.failures.size()==2,"audit continues after failures and returns nonzero");
    const auto report=auditLog.str();const auto summary=report.find("All failures:");
    check(report.find("PASS first: later check")!=std::string::npos&&summary!=std::string::npos&&report.find("first: failure one",summary)!=std::string::npos&&report.find("last: failure two",summary)!=std::string::npos,"audit ends with every failure and its context");
    std::ostringstream passingLog;UiAuditResults passing(passingLog);passing.check(true,"pass");check(passing.finish()==0,"audit returns zero when every check passes");
    const auto root=scratch.root;
    AudioActivity activity;IdlePolicy idle;activity.observe(0,false,1000);
    check(!idle.markersMoving(activity,1000),"silent callbacks cannot wake markers");
    activity.observe(.001f,false,1000);check(idle.markersMoving(activity,1249),"threshold hit is held for 250 ms");check(!idle.markersMoving(activity,1250),"markers park exactly at 250 ms");
    check(idle.awake(activity,2499)&&!idle.awake(activity,2500),"idle expires at 1500 ms");activity.observe(0,true,2600);check(idle.markersMoving(activity,2600),"shared transport-only marker policy");
    activity.observe(0,false,2601);idle.userInput(3000);check(idle.awake(activity,4499)&&!idle.awake(activity,4500),"input wake lasts 1500 ms");check(idle.pollIntervalMs(true)==33&&idle.pollIntervalMs(false)==250,"wake polling rates");
    FineDrag drag;drag.begin(0,.5);check(std::abs(drag.drag(22,false,220)-.6)<1e-12,"normal relative gain");check(std::abs(drag.drag(22,true,220)-.6)<1e-12,"Shift press at stationary pointer never jumps");check(std::abs(drag.drag(44,true,220)-.61)<1e-12,"Shift is ten times finer");check(std::abs(drag.drag(44,false,220)-.61)<1e-12,"Shift release never jumps");
    drag.drag(10000,false,220);drag.drag(10001,true,220);check(drag.drag(9979,false,220)<1,"bound anchors stay current");check(wheelDelta(1,0,false)==0&&wheelDelta(0,1,false)==0,"all knob wheels disabled");
    energy::ui::HarvestLights lights;energy::ui::LightInputs in;in.gate=true;in.state=1;in.progress=.4f;in.level=.2f;in.ratio=.7f;
    lights.advance(.06,in);check(lights.charge()>0&&lights.charge()<1,"120 ms rise interior");lights.advance(.06,in);check(lights.charge()==1,"120 ms rise completes");
    const auto running=lights.rotorForTesting();lights.advance(.033,in);check(lights.rotorForTesting()!=running,"rotor follows useful audio");
    in.active=false;in.level=0;const auto parked=lights.rotorForTesting();for(int n=0;n<80;++n)lights.advance(.033,in);
    check(lights.rotorForTesting()==parked,"rotor stays parked through silent callbacks");check(std::abs(lights.charge()-.2f)<1e-6f&&!lights.needsFrames(),"standby settles without perpetual frames");
    in.active=true;in.state=2;lights.advance(.1,in);check(lights.rotorForTesting()!=parked,"wake resumes from held phase");
    in.gate=false;lights.advance(.1,in);lights.advance(.1,in);check(lights.charge()==0,"200 ms off fade completes");
    lights.reset();in.gate=true;in.active=true;in.state=2;lights.advance(.1,in);lights.advance(.02,in);in.state=4;lights.advance(.1,in);lights.advance(.1,in);lights.advance(.05,in);check(std::abs(lights.charge()-.2f)<1e-6f,"250 ms standby fade completes");
    in.reducedMotion=true;const auto staticRotor=lights.rotorForTesting();for(int n=0;n<50;++n)lights.advance(.033,in);check(lights.rotorForTesting()==staticRotor,"reduced motion parks rotor");
    EnergyHarvesterProcessor p;p.prepareToPlay(48000,128);juce::AudioBuffer<float> buffer(2,128);juce::MidiBuffer midi;
    for(int n=0;n<100;++n){buffer.clear();p.processBlock(buffer,midi);}check(p.audioActivity.seen.load()==0,"processor silence never counts as activity");
    buffer.clear();buffer.setSample(0,0,.5f);p.processBlockBypassed(buffer,midi);check(p.audioActivity.seen.load()>0&&p.visualLevel.exchange(0)>=.5f,"bypass publishes real output and holds short peak");
    const auto vals=p.currentValues();auto backend=energy::presets::saveBackend(root,"Mine",vals);SaveFlow save;save.name="Keep";save.submit(backend);check(save.stage==SaveStage::saved,"verified first save");
    auto file=root.getChildFile("Mine/Keep.ehpreset");const auto bytes=energy::presets::serialize("Keep",vals);juce::MemoryBlock saved;file.loadFileAsData(saved);check(saved==bytes,"exact existing XML bytes read back");
    auto read=energy::presets::read(file);check(read&&read->name=="Keep"&&read->values==vals,"preset schema and values round-trip");
    SaveFlow copy;copy.name="Keep";copy.submit(backend);check(copy.stage==SaveStage::collision&&copy.defaultCollisionChoice==CollisionChoice::copy,"collision requires explicit choice, defaults to copy");copy.choose(CollisionChoice::cancel,backend);check(copy.nameBoxOpen()&&copy.name=="Keep","collision cancel retains name");copy.submit(backend);copy.choose(CollisionChoice::copy,backend);check(copy.savedName=="Keep 2"&&file.loadFileAsString().isNotEmpty(),"copy starts at 2");
    SaveFlow numbered;numbered.name="Keep";numbered.submit(backend);numbered.choose(CollisionChoice::copy,backend);check(numbered.savedName=="Keep 3","copy skips occupied name");
    auto changed=vals;changed["outputDb"]=3.2f;SaveFlow replace;replace.name="Keep";auto replacement=energy::presets::saveBackend(root,"Mine",changed);replace.submit(replacement);replace.choose(CollisionChoice::replace,replacement);check(energy::presets::read(file)->values.at("outputDb")==3.2f,"explicit Replace writes chosen bytes");
    for(const auto* bad:{"","/absolute","../escape","x/../../y"}){SaveFlow fail;fail.name="Keep typing";fail.submit(energy::presets::saveBackend(root,bad,vals));check(fail.nameBoxOpen()&&fail.name=="Keep typing"&&!fail.reason.empty(),"invalid folder retains name and reason");}
    const auto outside=root.getSiblingFile(root.getFileName()+"-outside");outside.createDirectory();
    std::error_code linkError;std::filesystem::create_directory_symlink(outside.getFullPathName().toStdString(),root.getChildFile("Outside link").getFullPathName().toStdString(),linkError);
    check(!linkError,"scratch symlink created");SaveFlow escaped;escaped.name="Keep typing";escaped.submit(energy::presets::saveBackend(root,"Outside link",vals));check(escaped.nameBoxOpen()&&!escaped.reason.empty()&&!outside.getChildFile("Keep typing.ehpreset").exists(),"symlink outside USER root is rejected");
    root.getChildFile("Outside link").deleteFile();outside.deleteRecursively();
    SaveFlow empty;empty.name="   ";empty.submit(backend);check(empty.nameBoxOpen()&&!empty.reason.empty(),"empty name stays open");
    auto blocked=root.getChildFile("Blocked");blocked.replaceWithText("a file");SaveFlow failure;failure.name="Retry";failure.submit(energy::presets::saveBackend(root,"Blocked",vals));check(failure.nameBoxOpen()&&failure.name=="Retry"&&!failure.reason.empty(),"folder-as-file failure is retained");
    failure.submit(energy::presets::saveBackend(root,"Mine",vals));check(failure.stage==SaveStage::saved,"retry with corrected folder succeeds");
    check(!backend.writeAndVerify("Keep",false).ok,"race-to-create cannot overwrite existing file");
    auto loose=root.getChildFile("Loose.ehpreset");loose.replaceWithData(bytes.getData(),bytes.getSize());auto nested=root.getChildFile("Mine/Deep/Nested.ehpreset");nested.getParentDirectory().createDirectory();nested.replaceWithData(bytes.getData(),bytes.getSize());
    bool unfiled=false,deep=false;for(const auto& item:energy::presets::userPresets(root)){if(item.file==loose)unfiled=item.folder=="Unfiled";if(item.file==nested)deep=item.folder=="Mine/Deep";}
    check(unfiled&&deep,"loose and nested USER presets are discoverable");
    int opens=0;auto missing=root.getChildFile("First Use");check(showPresetFolder(missing,[&](const juce::File& f){++opens;return f.isDirectory();}).wasOk()&&opens==1,"explicit Show Folder creates missing root");
    const auto error=showPresetFolder(blocked,[](const juce::File&){return true;});check(error.failed()&&error.getErrorMessage().contains(blocked.getFullPathName()),"Show Folder failure explains full path");
    auto bank=energy::presets::factory();for(auto item:energy::presets::userPresets(root))bank.push_back(item);juce::Random random(20261117);std::vector<bool> seen(bank.size(),false);for(int n=0;n<20000;++n){auto pick=energy::presets::randomPick(bank,bank.front().folder,bank.front().name,random);check(pick&&*pick!=0,"shuffle never reloads current identity");seen[*pick]=true;}
    check(std::count(seen.begin(),seen.end(),true)==int(bank.size())-1,"shuffle reaches whole factory and USER bank");
    root.deleteRecursively();std::cout<<"UI console: "<<checks<<" checks, 0 failures\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}}
