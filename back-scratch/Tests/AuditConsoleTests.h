#pragma once
#include "AuditUiPolicy.h"
#include "AuditPresetFiles.h"
#include "BackScratchEditor.h"
#include "PresetRowLayoutTests.h"
#include "ProcessorTests.h"
#include "GeneratedProcessorTests.h"
#include "PlaybackAlignmentTests.h"
#include "TimingStateTests.h"
#include "EditedProcessorTests.h"
#include "EditedSerializationTests.h"
#include "MotionVersionTests.h"
#include "TransportContinuityTests.h"
#include <stdexcept>

namespace backScratch::auditTests {
inline int runLogic(const juce::File& destination) {
    int count = 0;
    const auto check = [&](bool ok, const char* message) { ++count; if (!ok) throw std::runtime_error(message); };
    const auto near = [](double a, double b) { return std::abs(a - b) < 1.e-6; };
    vfd::ui::FineDrag drag;
    drag.begin(0, .3); check(near(drag.drag(25, false, 250), .4), "normal incremental gain");
    check(near(drag.drag(25, true, 250), .4), "Shift press at rest never jumps");
    check(near(drag.drag(50, true, 250), .41), "Shift is exactly one tenth");
    check(near(drag.drag(50, false, 250), .41), "Shift release at rest never jumps");
    check(near(drag.drag(75, false, 250), .51), "normal gain resumes at current value");
    check(near(drag.drag(10000, false), 1), "upper bound clamps");
    check(near(drag.drag(9975, false), .9), "upper bound reversal has no dead travel");
    check(near(drag.drag(-10000, false), 0), "lower bound clamps");
    check(near(drag.drag(-9975, false), .1), "lower bound reversal has no dead travel");
    check(auditUi::barWheel(.2f, 0, false, false, false) == 0, "sideways swipes ignored");
    check(auditUi::barWheel(.2f, .1f, false, false, false) == 0, "horizontal dominant swipes ignored");
    check(auditUi::barWheel(0, .1f, false, true, false) == 0, "inertial scroll ignored");
    check(near(auditUi::barWheel(0, .1f, false, false, false), .005), "normal vertical step");
    check(near(auditUi::barWheel(0, .1f, true, false, false), .0005), "fine vertical step");
    check(near(auditUi::barWheel(0, .1f, false, false, true), -.005), "reversed vertical step");
    check(near(auditUi::flashAt(1000, 1000), 1), "flash begins immediately");
    check(near(auditUi::flashAt(1000, 1060), .5), "flash midpoint at 60 ms");
    check(near(auditUi::flashAt(1000, 1120), 0), "flash over at 120 ms");
    check(near(auditUi::flashAt(0, 2000), 0), "no startup flash");
    check(near(auditUi::meterRelease(.1f, .9f, 33), .9), "meter instant attack");
    check(near(auditUi::meterRelease(1, 0, 180), std::exp(-1.0)), "meter 180 ms exponential release");
    check(auditUi::meterRelease(.001f, 0, 33) == 0, "meter settles exactly to zero");
    check(auditUi::meterSegments(.01f)==1,"quiet hit wakes first meter segment");
    check(auditUi::meterSegments(0)==0,"zero meter has no lit segments");
    check(auditUi::meterSegments(2)==14,"meter segment count clamps at full scale");
    vfd::ui::PeakHold peak;
    peak.push(.9f); peak.push(0); peak.push(.01f);
    check(near(peak.consume(), .9), "short hit survives intervening silence");
    check(peak.consume() == 0, "GUI consumes hit once");
    vfd::ui::AudioActivity activity; vfd::ui::IdlePolicy idle;
    activity.observe(0, false, 1000); check(!idle.markersMoving(activity, 1000), "silent callbacks don't wake markers");
    activity.observe(.1f, false, 1100); check(idle.markersMoving(activity, 1349), "marker silence grace");
    check(!idle.markersMoving(activity, 1350), "markers park after 250 ms");
    check(!idle.awake(activity, 2600), "settled screen sleeps");
    idle.userInput(2600); check(idle.awake(activity, 2601), "input wakes screen");
    activity.observe(0, true, 4000); check(idle.markersMoving(activity, 4001), "transport keeps meaningful timing");
    check(idle.pollIntervalMs(true) == 33 && idle.pollIntervalMs(false) == 250, "visible/hidden polling");

    // Real processor telemetry: a short delayed hit followed by zero blocks.
    BackScratchProcessor meterProcessor; processorTests::Head meterHead;
    meterProcessor.setPlayHead(&meterHead);meterProcessor.prepareToPlay(48000,128);
    juce::AudioBuffer<float> meterAudio(2,128);juce::MidiBuffer meterMidi;
    for(int block=0;block<40;++block) {
        meterAudio.clear();if(block==0)for(int channel=0;channel<2;++channel)meterAudio.setSample(channel,0,.5f);
        meterProcessor.processBlockBypassed(meterAudio,meterMidi);meterHead.beat+=128*meterHead.bpm/(60*48000);
    }
    check(meterProcessor.outputPeak(0)<.001f,"latest silent block has no hit");
    check(meterProcessor.consumeOutputPeak(0)>.49f && meterProcessor.consumeOutputPeak(1)>.49f,"real processor retains short hit across silent blocks");
    check(meterProcessor.consumeOutputPeak(0)==0,"real processor meter drains once");
    meterHead.playing=false;meterAudio.clear();meterProcessor.processBlock(meterAudio,meterMidi);
    check(!meterProcessor.uiAudioActivity().playing.load(),"real processor publishes stopped transport");
    meterProcessor.releaseResources();meterProcessor.setPlayHead(nullptr);

    // Geometry is pure; this does not create a component, peer, or GUI runtime.
    presetRowLayoutTests::run(check);
    using C = BackScratchEditor::Control;
    const std::array common {C::randomize,C::keepSub,C::phraseDuration,C::phraseLock,C::dotted,C::triplet,
        C::shiftLeft,C::shiftRight,C::randomPreset,C::previous,C::next,C::presets,C::save,C::load,C::pagePattern,C::pagePerform};
    const std::array tools {C::pencil,C::drawOptions,C::shapes,C::eraser,C::undo,C::redo};
    const std::array perform {C::engage,C::quantize,C::retrigger,C::every,C::lookback,C::mix,C::depth,C::output,
        C::slotA,C::slotB,C::slotC,C::slotD,C::slotE,C::slotF,C::slotG,C::slotH,C::chain,C::split,C::history};
    for (const bool performance : {false, true}) {
        std::vector<C> controls(common.begin(), common.end());
        if (performance) controls.insert(controls.end(), perform.begin(), perform.end());
        else controls.insert(controls.end(), tools.begin(), tools.end());
        for (size_t i = 0; i < controls.size(); ++i) {
            auto a = BackScratchEditor::controlBounds(controls[i]);
            check(BackScratchEditor::designViewport().contains(a), "hit target contained in device");
            for (float scale : BackScratchEditor::sizeChoices) {
                const float minimum = scale == .9f ? 24 : 27 * scale;
                check(a.getWidth()*auditUi::artToEditor*scale + .01f >= minimum
                    && a.getHeight()*auditUi::artToEditor*scale + .01f >= minimum, "minimum key target at 90/100/150%");
            }
            for (size_t j = i+1; j < controls.size(); ++j)
                check(!a.intersects(BackScratchEditor::controlBounds(controls[j])), "sibling hit cells never overlap");
        }
    }
    check(BackScratchEditor::controlBounds(C::pencil).getBottom() < typeRestore::presetName().getY(), "drawing tools clear the restored hero row");
    check(!BackScratchEditor::sizeFits(.9f, {0,0,1440,800}), "800 px work area greys out oversized choices");

    const auto scratch = destination.getNonexistentChildFile("audit-files", "", false);
    check(scratch.createDirectory().wasOk(), "create local test folder");
    struct Cleanup { juce::File file; ~Cleanup() { file.deleteRecursively(); } } cleanup {scratch};
    const auto root = scratch.getChildFile("user");
    check(auditUi::validUserFolder(root, "Bass/Deep"), "nested USER subfolder accepted");
    for (const auto* bad : {"../escape", "/tmp/escape", "Bass/../escape", "Bass\\escape", "a:b"})
        check(!auditUi::validUserFolder(root, bad), "escaping/invalid folder rejected");
    check(root.createDirectory().wasOk(), "create USER root");
    const auto outside = scratch.getChildFile("outside"); outside.createDirectory();
    std::error_code symlinkError;
    std::filesystem::create_directory_symlink(vfd::ui::detail::toFilesystemPath(outside),
                                              vfd::ui::detail::toFilesystemPath(root.getChildFile("link")), symlinkError);
    check(!symlinkError && !auditUi::validUserFolder(root, "link/escape"), "symlink cannot escape USER root");
    BackScratchProcessor p;
    p.randomizePattern();
    const auto parametersBefore = [&] { juce::MemoryBlock b; for(auto* v:p.getParameters()) {auto f=v->getValue();b.append(&f,sizeof f);}return b; }();
    const auto before = p.currentPresetName();
    const auto xml = p.presetXml("Exact");
    const auto exactBytes = auditUi::presetBytes(xml.get());
    const auto oldFile = scratch.getChildFile("Exact.backscratch");
    check(p.savePreset(oldFile).wasOk(), "old preset writer remains available");
    juce::MemoryBlock oldBytes; oldFile.loadFileAsData(oldBytes);
    check(oldBytes == exactBytes, "verified serializer is byte identical to released writer");
    auto backend = auditUi::presetBackend(root, "Bass", [&p](const juce::String& name) {
        const auto data = p.presetXml(juce::File::createLegalFileName(name)); return auditUi::presetBytes(data.get()); });
    const auto identity = p.currentPresetName();
    vfd::ui::SaveFlow flow; flow.name="Exact"; flow.submit(backend);
    check(flow.stage == vfd::ui::SaveStage::saved && p.currentPresetName()==identity, "file write alone never announces metadata success");
    juce::MemoryBlock written; auditUi::presetFile(root.getChildFile("Bass"), "Exact").loadFileAsData(written);
    check(written == exactBytes, "new flow writes exact old bytes");
    flow = {}; flow.name="Exact"; flow.submit(backend);
    check(flow.stage == vfd::ui::SaveStage::collision, "duplicate requires a choice");
    check(vfd::ui::SaveFlow::defaultCollisionChoice == vfd::ui::CollisionChoice::copy, "copy is default collision choice");
    flow.choose(vfd::ui::CollisionChoice::cancel, backend);
    check(flow.nameBoxOpen() && flow.name=="Exact", "collision cancel keeps typing");
    flow.submit(backend); flow.choose(vfd::ui::CollisionChoice::copy, backend);
    check(flow.savedName=="Exact 2", "copy gets unused suffix");
    auto copyXml=juce::XmlDocument::parse(auditUi::presetFile(root.getChildFile("Bass"), "Exact 2"));
    check(copyXml && copyXml->getStringAttribute("name")=="Exact 2", "copy metadata matches actual copy name");
    flow={};flow.name="Exact";flow.submit(backend);flow.choose(vfd::ui::CollisionChoice::copy,backend);
    check(flow.savedName=="Exact 3", "copy skips occupied suffixes");
    flow={};flow.name="Exact";flow.submit(backend);flow.choose(vfd::ui::CollisionChoice::replace,backend);
    check(flow.stage==vfd::ui::SaveStage::saved, "explicit Replace succeeds");
    const auto blocked = root.getChildFile("blocked"); blocked.replaceWithText("file blocks folder");
    const auto failedBackend = auditUi::presetBackend(root,"blocked",[&](const juce::String&){return exactBytes;});
    flow={};flow.name="Keep my typing";flow.submit(failedBackend);
    check(flow.nameBoxOpen() && flow.name=="Keep my typing" && !flow.reason.empty(), "failed save keeps name and explains reason");
    flow.submit(backend);check(flow.stage==vfd::ui::SaveStage::saved,"failed save retries without losing name");
    check(!vfd::ui::writePresetVerified(auditUi::presetFile(root.getChildFile("Bass"),"Exact"),exactBytes,false).ok,"race-to-create never overwrites");
    p.presetSaved("Verified name");
    check(p.currentPresetName()=="Verified name", "metadata changes only after explicit verified completion");
    juce::MemoryBlock parametersAfter;for(auto* v:p.getParameters()){auto f=v->getValue();parametersAfter.append(&f,sizeof f);}
    check(parametersAfter==parametersBefore,"save completion never edits audio parameters");
    check(before.isNotEmpty(),"generated roll had a name");

    // Non-ASCII (Japanese, Chinese, Korean + emoji) root, subfolder, and preset name round-trip.
    {
        const auto uniRoot = scratch.getChildFile(juce::String::fromUTF8(
            "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E_\xE4\xB8\xAD\xE6\x96\x87_\xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4_\xF0\x9F\x8E\xB5\xF0\x9F\x94\xA5"));
        const auto uniFolder = juce::String::fromUTF8(
            "\xE6\x97\xA5\xE6\x9C\xAC/\xE4\xB8\xAD\xE6\x96\x87_\xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4_\xF0\x9F\x8E\xB5");
        const auto uniName = juce::String::fromUTF8(
            "\xE3\x82\xB9\xE3\x82\xAF\xE3\x83\xA9\xE3\x83\x83\xE3\x83\x81_\xE9\x9F\xB3\xE8\x89\xB2_\xEC\x8A\xA4\xED\x81\xAC\xEB\x9E\x98\xEC\xB9\x98_\xF0\x9F\x94\xA5");
        check(uniRoot.createDirectory().wasOk(), "create Unicode USER root");
        check(auditUi::validUserFolder(uniRoot, uniFolder), "Unicode nested USER subfolder accepted");
        check(!auditUi::validUserFolder(uniRoot, "../escape"), "escaping relative path rejected under Unicode root");
        auto uniBackend = auditUi::presetBackend(uniRoot, uniFolder, [&p](const juce::String& name) {
            const auto data = p.presetXml(juce::File::createLegalFileName(name));
            return auditUi::presetBytes(data.get());
        });
        vfd::ui::SaveFlow uniFlow;
        uniFlow.name = uniName.toStdString();
        uniFlow.submit(uniBackend);
        check(uniFlow.stage == vfd::ui::SaveStage::saved, "Unicode preset saves cleanly");
        const auto savedFile = auditUi::presetFile(uniRoot.getChildFile(uniFolder), uniName);
        check(savedFile.existsAsFile(), "Unicode preset file exists on disk");
        BackScratchProcessor reloaded;
        check(reloaded.loadPreset(savedFile).wasOk(), "Unicode preset reloads cleanly");
        check(reloaded.currentPresetName() == juce::File::createLegalFileName(uniName), "Unicode preset name preserved on reload");
        vfd::ui::SaveFlow uniDup;
        uniDup.name = uniName.toStdString();
        uniDup.submit(uniBackend);
        check(uniDup.stage == vfd::ui::SaveStage::collision, "Unicode duplicate triggers collision");
        uniDup.choose(vfd::ui::CollisionChoice::copy, uniBackend);
        check(uniDup.stage == vfd::ui::SaveStage::saved, "Unicode collision copy saves cleanly");
        check(auditUi::presetFile(uniRoot.getChildFile(uniFolder), uniName + " 2").existsAsFile(), "Unicode copy file exists on disk");
    }
    std::cout << "AuditLogic: " << count << " checks passed\n";
    return 0;
}
inline int runProcessors() {
    runProcessorTests(); runGeneratedProcessorTests(); runPlaybackAlignmentTests(); runTimingStateTests();
    runEditedProcessorTests(); runEditedSerializationTests(); runMotionVersionTests(); runTransportContinuityTests();
    std::cout << "AuditProcessors: 8 existing processor suites passed (console/offline only)\n";
    return 0;
}
}
