#include "VfdUiLogic.h"
#include "VfdInfoLayout.h"
#include <iostream>
#include <map>
#include <limits>
using namespace vfd::ui;
int checks=0,failures=0;
void check(bool ok,const char* message){++checks;if(!ok){++failures;std::cerr<<"FAIL "<<message<<'\n';}}
int main(){
    // Golden scales come from HEAD's 480 x 708 card fitted to each editor's 100% window.
    struct InfoCase { float width,height,baseline; };
    for(const auto base:{InfoCase{550,736,1},InfoCase{660,855,1},InfoCase{540,688,660.f/708},
                         InfoCase{1033,672,644.f/708},InfoCase{518,691,663.f/708},
                         InfoCase{521,718,690.f/708},InfoCase{1055,717,689.f/708},
                         InfoCase{700,942,1},InfoCase{660,839,1},InfoCase{650,849,1}}){
        float previous=0;
        for(const float zoom:{.9f,1.f,1.25f,1.5f}){
            const auto layout=vfd::InfoLayout::forEditor(base.width*zoom,base.height*zoom,base.width,base.height,zoom,14);
            check(std::abs(layout.scale-base.baseline*zoom)<.00001f,"INFO preserves BEFORE scale times editor zoom");
            check(layout.scale>previous,"INFO grows continuously past 100 percent");previous=layout.scale;
            check(layout.viewportWidth==480&&layout.viewportHeight==708,"INFO full card retains exact text measure without scrollbar");
            check(std::abs(layout.x-(base.width*zoom-480*layout.scale)*.5f)<=.501f,"INFO card centred to the nearest pixel");
        }
    }
    const auto shortInfo=vfd::InfoLayout::forEditor(825,600,550,736,1.5f,14);
    check(shortInfo.scale==1.5f&&shortInfo.viewportHeight==372&&shortInfo.viewportWidth==494,
          "INFO short window reserves scrollbar width without changing zoom or card measure");
    const auto roundedInfo=vfd::InfoLayout::forEditor(466,621,518,691,466.f/518,14);
    check(roundedInfo.viewportWidth==480&&roundedInfo.viewportHeight==708,
          "INFO integer-rounded 90 percent editor does not acquire a spurious scrollbar");
    auto measure=[](const std::string& s){return float(s.size()*6);};
    check(fitLabel("Full label","Short",100,measure)=="Full label","full label");
    check(fitLabel("Full label","Short",35,measure)=="Short","explicit short form");
    check(fitLabel("Full label words","",60,measure)=="Full label","drop trailing words");
    check(fitLabel("Unbreakable","",10,measure).empty(),"no squeezing single word");
    check(fitLabel("Label","L",0,measure).empty(),"zero width");
    check(scaled(keyTargetPx,.9f)>=24,"90 percent hit floor");
    check(minimumTextPx==10&&controlTextPx==11&&infoMinimumTextPx==12,"approved floors");
    FineDrag drag;drag.begin(0,.2);
    check(std::abs(drag.drag(80,false)-.52)<1e-12,"normal drag");
    check(std::abs(drag.drag(80,true)-.52)<1e-12,"Shift press no jump");
    check(std::abs(drag.drag(90,true)-.524)<1e-12,"fine is ten times slower");
    check(std::abs(drag.drag(90,false)-.524)<1e-12,"Shift release no jump");
    check(std::abs(drag.drag(100,false)-.564)<1e-12,"normal resumes at current value");
    drag.begin(0,.99);check(drag.drag(100,false)==1,"upper bound");check(drag.drag(90,false)<1,"anchor updates at bound");
    drag.begin(0,.01);check(drag.drag(-100,false)==0,"lower bound");check(drag.drag(-90,false)>0,"reverse lower bound");
    for(double x:{-10.,0.,10.})for(double y:{-10.,0.,10.})check(wheelDelta(x,y,false)==0,"wheel disabled by default");
    check(wheelDelta(1,.1,false,WheelPolicy::verticalSteps)==0,"sideways rejected");
    check(wheelDelta(0,99,false,WheelPolicy::verticalSteps)==.005,"large wheel bounded");
    check(wheelDelta(0,-.01,true,WheelPolicy::verticalSteps)==-.0005,"fine wheel");
    check(wheelDelta(0,std::numeric_limits<double>::quiet_NaN(),false,WheelPolicy::verticalSteps)==0,"invalid wheel");
    PeakHold hold;hold.push(.9f);hold.push(.1f);check(hold.consume()==.9f,"peak keeps loudest between redraws");check(hold.consume()==0,"peak consume resets");
    AudioActivity audio;IdlePolicy idle;
    check(!idle.awake(audio,0)&&!idle.markersMoving(audio,0),"starts idle");
    audio.observe(0,false,1000);check(!idle.markersMoving(audio,1001),"silent callbacks never wake");
    audio.observe(.1f,false,1000);check(idle.markersMoving(audio,1249),"signal hold");check(!idle.markersMoving(audio,1250),"parks at 250 ms");
    check(idle.awake(audio,2499)&&!idle.awake(audio,2500),"idle at 1.5 seconds");
    audio.observe(0,true,3000);check(idle.markersMoving(audio,9000),"transport moving");
    audio.observe(0,false,9000);check(!idle.markersMoving(audio,9000),"stop does not fake a signal");
    idle.userInput(9000);check(idle.awake(audio,9000)&&!idle.awake(audio,10500),"input wakes at once");
    audio.observe(.1f,false,11000);check(idle.markersMoving(audio,11000),"audio resumes current phase");
    check(idle.pollIntervalMs(true)==33&&idle.pollIntervalMs(false)==250,"cheap signal polling");
    std::map<std::string,std::string> disk{{"Bass","old"},{"Bass 2","other"}};bool fail=false, verified=false;
    SaveBackend backend{[&](auto n){return disk.count(n)!=0;},[&](auto n,bool replace)->WriteResult{
        if(fail)return {false,"Folder is read-only"};if(disk.count(n)&&!replace)return {false,"Name appeared"};
        disk[n]="new";verified=disk[n]=="new";return {verified,{}};}};
    SaveFlow flow;flow.name="  ";flow.submit(backend);check(flow.nameBoxOpen()&&flow.reason=="Enter a preset name","empty name stays open");
    flow.name="Bass";flow.submit(backend);check(flow.stage==SaveStage::collision&&disk["Bass"]=="old","collision does not overwrite");
    check(SaveFlow::defaultCollisionChoice==CollisionChoice::copy,"copy default");
    flow.choose(CollisionChoice::cancel,backend);check(flow.stage==SaveStage::editing&&flow.name=="Bass","collision cancel retains typing");
    flow.submit(backend);flow.choose(CollisionChoice::copy,backend);check(flow.savedName=="Bass 3"&&disk["Bass"]=="old"&&verified,"numbered copy skips used names");
    SaveFlow replace;replace.name="Bass";replace.submit(backend);replace.choose(CollisionChoice::replace,backend);check(replace.stage==SaveStage::saved&&disk["Bass"]=="new","explicit replace");
    fail=true;SaveFlow retry;retry.name="Typed Name";retry.submit(backend);check(retry.nameBoxOpen()&&retry.name=="Typed Name"&&retry.reason=="Folder is read-only","failure retains name and reason");
    fail=false;retry.submit(backend);check(retry.stage==SaveStage::saved&&retry.reason.empty(),"retry succeeds");
    SaveFlow copyFailure;copyFailure.name="Bass";copyFailure.submit(backend);fail=true;copyFailure.choose(CollisionChoice::copy,backend);check(copyFailure.nameBoxOpen()&&copyFailure.name=="Bass","copy failure preserves original typing");
    SaveFlow cancel;cancel.name="Never";cancel.cancel();cancel.submit(backend);check(cancel.stage==SaveStage::cancelled&&!disk.count("Never"),"cancel never writes");
    std::cout<<"UiLogicTests: "<<checks<<" checks, "<<failures<<" failures\n";return failures?1:0;
}
