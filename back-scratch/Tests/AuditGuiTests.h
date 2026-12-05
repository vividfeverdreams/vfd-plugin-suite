#pragma once
// CLAUDE ONLY outside sandbox. Synthetic JUCE events; never moves the system pointer.
#include "BackScratchEditor.h"
#include "AuditUiPolicy.h"
#include "AuditPresetFiles.h"
#include "VfdInfo.h"
#include "TypeRestoreStyle.h"
#include "TypeRestoreSave.h"
#include "InteractionTests.h"
#include "GridEditorInteractionTests.h"
#include "HostKeysRun.h"

namespace backScratch {
struct AuditUiProbe {
    static void tick(BackScratchEditor& e) { e.timerCallback(); }
    static float flash(const BackScratchEditor& e) { return e.flash; }
    static void flashElapsed(BackScratchEditor& e, std::uint64_t ms) { e.flashStarted = vfd::ui::monotonicMs() - ms; tick(e); }
    static void save(BackScratchEditor& e, const juce::File& folder) { e.saveToFolder(folder); }
    static typeRestore::PresetSavePanel* panel(BackScratchEditor& e) {
        return e.saveWindow ? dynamic_cast<typeRestore::PresetSavePanel*>(e.saveWindow->getContentComponent()) : nullptr;
    }
    static void closeSave(BackScratchEditor& e) { if (e.saveWindow) e.saveWindow->exitModalState(0); }
    static void waitingPaint(BackScratchEditor& e, juce::Graphics& g) {
        auto d = e.scratchProcessor.displayState(); d.engaged = !e.scratchProcessor.isEngaged();
        // Clear the PERFORM area before painting a different state. Preserve
        // the child-painted knob/INFO key outside this screen-only clip.
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(e.patternBounds().expanded(1).transformedBy(e.designToEditor()).getSmallestIntegerContainer());
        e.paintEnclosure(g);
        g.addTransform(e.designToEditor()); e.drawPerformPage(g, d);
    }
    static bool visible(const BackScratchEditor& e, BackScratchEditor::Control c) { return e.isControlVisible(c); }
};
}
namespace backScratch::auditGui {
inline int run(const juce::File& directory) {
    using C = BackScratchEditor::Control;
    using namespace interactionTests;
    using gridEditorInteractionTests::pumpMessagesUntil;
    directory.createDirectory();
    BackScratchProcessor::setUserPresetRootForTesting(directory.getNonexistentChildFile("user", "", false));
    int checks = 0, shots = 0;
    const auto expect = [&](bool ok, const char* text) { ++checks; check(ok, text); };
    const auto write = [&](const juce::Image& image, const juce::String& name) {
        juce::FileOutputStream stream(directory.getChildFile(name + ".png"));
        stream.setPosition(0); stream.truncate();
        expect(image.isValid() && stream.openedOk() && juce::PNGImageFormat().writeImageToStream(image, stream), "audit snapshot written");
        ++shots;
    };
    const auto corners = [&](const juce::Image& image) {
        for (int x : {0,image.getWidth()-1}) for (int y : {0,image.getHeight()-1}) {
            const auto pixel = image.getPixelAt(x,y);
            expect(pixel.getAlpha()==255 && pixel != juce::Colour::fromRGB(28,4,7)
                && pixel.getBrightness() > .06f, "window corners contain opaque shell material");
        }
    };
    for (float scale : BackScratchEditor::sizeChoices) {
        const auto suffix = juce::String(juce::roundToInt(scale*100));
        BackScratchProcessor p; p.setEditorScale(scale);
        BackScratchEditor e(p); e.setVisible(true);
        expect(e.getWidth()==juce::roundToInt(700*scale) && e.getHeight()==juce::roundToInt(942*scale), "saved size reopens exactly");
        auto image = e.createComponentSnapshot(e.getLocalBounds()); corners(image); write(image,"pattern-"+suffix);
        // Actual contrast over dimmed/empty key plates, both of which remain selectable.
        click(e,C::pagePerform); p.setKeepSub(false);
        image=e.createComponentSnapshot(e.getLocalBounds());write(image,"perform-sub-off-empty-"+suffix);
        for (auto c : {C::slotB,C::slotH,C::split}) {
            const auto box=BackScratchEditor::controlBounds(c);
            const auto point=juce::Point<float>(box.getX()+4,box.getCentreY()).transformedBy(e.designToEditor()).roundToInt();
            const auto pixel=image.getPixelAt(point.x,point.y);
            expect(std::abs(int(pixel.getRed())-22)<5 && std::abs(int(pixel.getGreen())-10)<5
                && std::abs(int(pixel.getBlue())-13)<5,"empty and split plates remain solid #160A0D");
        }
        click(e,C::slotB);expect(p.selectedSlot()==1,"empty slot remains selectable");click(e,C::slotA);
        // Shift modifier transitions through the real editor, with one balanced host gesture.
        p.setValue("outputTrim",0);GestureCounter gestures;
        auto* output=p.parameters().getParameter("outputTrim");output->addListener(&gestures);
        const auto start=BackScratchEditor::controlBounds(C::output).getCentre();
        const auto moved=start.translated(25,0);
        const auto barEvent=[&](juce::Point<float> point,bool shift) {
            auto base=event(e,point,start,true);
            return juce::MouseEvent(base.source,base.position,juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier
                | (shift?juce::ModifierKeys::shiftModifier:0)),1,0,0,0,0,&e,&e,base.eventTime,base.getMouseDownPosition().toFloat(),base.eventTime,1,true);
        };
        e.mouseDown(barEvent(start,false));e.mouseDrag(barEvent(moved,false));const auto value=p.parameterValue("outputTrim");
        e.mouseDrag(barEvent(moved,true));expect(p.parameterValue("outputTrim")==value,"pressing Shift mid-bar-drag never jumps");
        e.mouseDrag(barEvent(moved,false));expect(p.parameterValue("outputTrim")==value,"releasing Shift mid-bar-drag never jumps");
        e.mouseDrag(barEvent(moved.translated(25,0),true));
        expect(p.parameterValue("outputTrim")>value && p.parameterValue("outputTrim")<value+1,"fine bar drag continues from current value");
        e.mouseUp(barEvent(moved,true));expect(gestures.begins==1 && gestures.ends==1,"bar drag is one host gesture");
        output->removeListener(&gestures);
        juce::MouseWheelDetails wheel{};wheel.deltaX=.2f;const auto before=p.parameterValue("outputTrim");
        e.mouseWheelMove(barEvent(start,false),wheel);expect(p.parameterValue("outputTrim")==before,"sideways swipe cannot lower OUTPUT");
        // Each drawn cap immediately darkens on hold, then returns on cancellation.
        for (auto c : {C::pagePattern,C::pagePerform,C::engage,C::slotC,C::save,C::randomPreset,C::phraseLock,C::dotted}) {
            const auto point=BackScratchEditor::controlBounds(c).getCentre();e.mouseMove(event(e,point,point));
            const auto up=e.createComponentSnapshot(e.getLocalBounds());e.mouseDown(event(e,point,point));
            const auto down=e.createComponentSnapshot(e.getLocalBounds());
            const auto clip=BackScratchEditor::controlBounds(c).transformedBy(e.designToEditor()).getSmallestIntegerContainer();
            int darkened=0;
            for(int y=clip.getY();y<clip.getBottom();++y)for(int x=clip.getX();x<clip.getRight();++x)
                if(down.getPixelAt(x,y).getBrightness()<up.getPixelAt(x,y).getBrightness()-.005f)++darkened;
            expect(darkened>10,"held key darkens immediately");
            e.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));e.mouseUp(event(e,point,point));
        }
        auto* knob=dynamic_cast<juce::Slider*>(e.findChildWithID("phrase-duration"));expect(knob!=nullptr,"LENGTH knob exists");
        p.setPhraseDurationChoice(3);
        const auto kp=knob->getLocalBounds().toFloat().getCentre();
        knob->mouseDown(knobEvent(*knob,kp,kp,false,juce::ModifierKeys::leftButtonModifier));
        const auto km=kp.translated(0,-30);knob->mouseDrag(knobEvent(*knob,km,kp,true,juce::ModifierKeys::leftButtonModifier));
        const auto choice=p.phraseDurationChoice();
        knob->mouseDrag(knobEvent(*knob,km,kp,true,juce::ModifierKeys::leftButtonModifier|juce::ModifierKeys::shiftModifier));
        expect(p.phraseDurationChoice()==choice,"LENGTH Shift press never jumps");
        knob->mouseDrag(knobEvent(*knob,km,kp,true,juce::ModifierKeys::leftButtonModifier));
        expect(p.phraseDurationChoice()==choice,"LENGTH Shift release never jumps");knob->mouseUp(knobEvent(*knob,km,kp,true,0));
        wheelKnob(*knob,false);expect(p.phraseDurationChoice()==choice,"LENGTH ignores accidental wheel input");
        knob->mouseDown(knobEvent(*knob,kp,kp,false,juce::ModifierKeys::rightButtonModifier));
        expect(juce::Component::getCurrentlyModalComponent()!=nullptr,"LENGTH right-click opens native lock/reset menu");
        e.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
        pumpMessagesUntil([]{return juce::Component::getCurrentlyModalComponent()==nullptr;});
        // The waiting lamp is paint-only and stable across time.
        auto waiting=e.createComponentSnapshot(e.getLocalBounds());{juce::Graphics g(waiting);AuditUiProbe::waitingPaint(e,g);}
        AuditUiProbe::tick(e);
        auto waitingAgain=e.createComponentSnapshot(e.getLocalBounds());{juce::Graphics g(waitingAgain);AuditUiProbe::waitingPaint(e,g);}
        const auto lamp=juce::Point<float>(258,344).transformedBy(e.designToEditor()).roundToInt();
        expect(waiting.getPixelAt(lamp.x,lamp.y)==waitingAgain.getPixelAt(lamp.x,lamp.y),"waiting amber lamp does not blink");
        write(waiting,"waiting-amber-"+suffix);
        click(e,C::randomize);expect(AuditUiProbe::flash(e)>0,"RANDOMIZE flash begins on activation");
        AuditUiProbe::flashElapsed(e,121);expect(AuditUiProbe::flash(e)==0,"RANDOMIZE flash ends within 120 ms");
        click(e,C::pagePattern);p.setPhraseLocked(true);
        // Undo icon availability: one edit enables Undo; undo enables Redo.
        p.copyPatternToSlot(0,1);expect(p.canUndoPatternEdit(),"one slot edit enables undo");
        write(e.createComponentSnapshot(e.getLocalBounds()),"undo-available-"+suffix);
        p.undoPatternEdit();expect(p.canRedoPatternEdit(),"undo enables redo");
        write(e.createComponentSnapshot(e.getLocalBounds()),"redo-available-"+suffix);
        p.presetSaved("An unusually long favourite scratch name with a very long ending");
        const auto presetPoint=BackScratchEditor::controlBounds(C::presets).getCentre();e.mouseMove(event(e,presetPoint,presetPoint));
        expect(e.getTooltip().contains(p.currentPresetName()),"ellipsized preset retains its complete hover name");
        write(e.createComponentSnapshot(e.getLocalBounds()),"long-preset-"+suffix);
        const juce::String tipText("Drag sideways. Shift makes each new movement ten times finer.");
        const auto tipBounds=e.getLookAndFeel().getTooltipBounds(tipText,{0,0},{0,0,2000,2000});
        expect(tipBounds.getHeight()<=std::ceil(32*scale),"single-line tooltip is sized to its scaled text");
        juce::Image tip(juce::Image::RGB,tipBounds.getWidth(),tipBounds.getHeight(),true);
        {juce::Graphics g(tip);e.getLookAndFeel().drawTooltip(g,tipText,tip.getWidth(),tip.getHeight());}
        write(tip,"tooltip-"+suffix);
        const auto face=juce::Typeface::createSystemTypefaceFor(BinaryData::ChakraPetchSemiBold_ttf,BinaryData::ChakraPetchSemiBold_ttfSize);
        const auto numbers=typeRestore::font(face,18);
        expect(numbers.getTypefacePtr()==face && numbers.getHeight()==18,"readouts retain the embedded Chakra Petch face and BEFORE size");
        auto* info=dynamic_cast<juce::Button*>(findNamed(e,"INFO"));auto* overlay=dynamic_cast<vfd::InfoOverlay*>(findNamed(e,"VFD Info Page"));
        expect(info && overlay && overlay->getParentComponent()==&e,"INFO is outside the art transform");
        expect(info->getHeight()>=juce::roundToInt(27*scale),"INFO target follows footer rule");
        info->onClick();write(e.createComponentSnapshot(e.getLocalBounds()),"info-top-"+suffix);
        auto& viewport=overlay->scrollViewport();viewport.setViewPosition(0,10000);
        write(e.createComponentSnapshot(e.getLocalBounds()),"info-footer-"+suffix);
        overlay->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
        expect(!overlay->isVisible() && !e.keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)),"INFO close restores host space");
        e.showStatus("This preset contains invalid timing or shift settings. Please choose another file.",true);
        write(e.createComponentSnapshot(e.getLocalBounds()),"long-status-"+suffix);
        const auto text=BackScratchEditor::statusBounds(false,true).getCentre();e.mouseMove(event(e,text,text));
        expect(e.getTooltip()==e.statusText(),"full shortened error is available on hover");
        e.showStatus({});
        click(e,C::drawOptions);auto* popup=juce::Component::getCurrentlyModalComponent();
        expect(popup && popup->getParentComponent()==nullptr,"drawing menu floats beyond editor");
        expect(e.getLookAndFeel().getPopupMenuFont().getHeight()==16,"menu font stays 16 px at every zoom");
        write(popup->createComponentSnapshot(popup->getLocalBounds()),"native-menu-"+suffix);
        e.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
        pumpMessagesUntil([]{return juce::Component::getCurrentlyModalComponent()==nullptr;});
        expect(!e.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)),"menu close leaves Return with host");
    }
    expect(hostKeysRun::checkStatusLines(std::cout)==0,"all existing long statuses retain fixed-width glyphs");
    // Actual editor save dialog: failure retains both fields; only success closes it.
    const auto saveRoot=BackScratchProcessor::userPresetRoot();
    for (float scale : BackScratchEditor::sizeChoices) {
        const auto percent=juce::String(juce::roundToInt(scale*100));
        const auto saveSuffix=percent=="100" ? juce::String() : "-"+percent;
        BackScratchProcessor::setUserPresetRootForTesting(saveRoot.getChildFile("save-"+percent));
        BackScratchProcessor p;p.setEditorScale(scale);BackScratchEditor e(p);e.setVisible(true);
        const auto root=BackScratchProcessor::userPresetRoot();root.createDirectory();root.getChildFile("blocked").replaceWithText("blocked");
        AuditUiProbe::save(e,root);auto* panel=AuditUiProbe::panel(e);expect(panel!=nullptr,"native save panel opens");
        expect(panel->getWidth()==juce::roundToInt(440*scale) && panel->getHeight()==juce::roundToInt(200*scale),"save panel follows editor scale");
        expect(std::abs(panel->nameEditor().getFont().getHeight()-14*scale)<.001f
            && panel->nameEditor().getFont().getTypefacePtr()==panel->getLookAndFeel().getPopupMenuFont().getTypefacePtr(),"save fields and collision menu use scaled Chakra Petch");
        panel->nameEditor().setText("Keep my typing");panel->folderEditor().setText("blocked");panel->submit();
        expect(AuditUiProbe::panel(e)==panel && panel->nameEditor().getText()=="Keep my typing"
            && panel->folderEditor().getText()=="blocked" && !panel->state().reason.empty(),"failed save keeps both typed fields and a reason");
        write(panel->createComponentSnapshot(panel->getLocalBounds()),"save-retry"+saveSuffix);
        panel->folderEditor().setText("Audit");panel->submit();
        pumpMessagesUntil([&]{return AuditUiProbe::panel(e)==nullptr;});
        expect(p.currentPresetName()=="Keep my typing","successful save updates displayed identity");
        expect(auditUi::presetFile(root.getChildFile("Audit"),"Keep my typing").existsAsFile(),"successful save published file");
        const auto nested=root.getChildFile("Audit/Nested/Deep.backscratch");
        p.randomizePattern();expect(p.savePreset(nested).wasOk(),"nested USER test preset writes unchanged schema");
        p.randomizePattern();const auto choices=e.randomPresetChoices();
        expect(std::any_of(choices.begin(),choices.end(),[&](const auto& c){return c.file==nested;}),"shuffle discovers nested USER presets");
        p.selectBankPreset(int(bankPresets().size())-1);p.setPhraseDurationChoice(6);p.setPhraseTimingChoice(2);p.setPhraseLocked(true);
        click(e,C::next);expect(p.selectedBankPreset()==-1 && p.phraseDurationChoice()==6 && p.phraseTimingChoice()==2,"factory-to-USER arrow preserves absolute length/timing lock");
        click(e,C::next);expect(p.currentPresetName()=="Deep","next arrow reaches nested USER preset");
        click(e,C::next);expect(p.selectedBankPreset()==0,"USER arrows wrap to first factory");
        AuditUiProbe::save(e,root.getChildFile("Audit"));panel=AuditUiProbe::panel(e);
        expect(panel!=nullptr,"duplicate save opens naming dialog");panel->nameEditor().setText("Keep my typing");panel->submit();
        auto* collision=juce::Component::getCurrentlyModalComponent();
        expect(collision && collision->getParentComponent()==nullptr,"collision choices are a native floating menu");
        write(collision->createComponentSnapshot(collision->getLocalBounds()),"save-copy-default"+saveSuffix);
        collision->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
        pumpMessagesUntil([&]{return AuditUiProbe::panel(e)==nullptr;});
        expect(p.currentPresetName()=="Keep my typing 2" && auditUi::presetFile(root.getChildFile("Audit"),"Keep my typing 2").existsAsFile(),"Return chooses Save a copy and preserves original");
    }
    std::cout<<"AuditGUI: "<<checks<<" checks, "<<shots<<" snapshots passed (synthetic JUCE events only)\n";
    return 0;
}
}
