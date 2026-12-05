#pragma once
#include "VfdPresetFiles.h"
#include "GrooveRecallTest.h"

static void testAudit20261117()
{
    std::puts ("2026-11-17 history, files and display policy");
    // S-2: browsing away from an edited factory groove and back recalls its
    // saved values and clears '*'. Undo, rather than preset reload, keeps edits.
    StutterProcessor browsed, factory, nextFactory;
    browsed.loadFactory (0); factory.loadFactory (0); nextFactory.loadFactory (1);
    browsed.nudge (1);
    const auto editedPattern = browsed.getPattern();
    const auto editedParameters = auditCompat::parameters (browsed);
    const auto editedValues = grooveRecallTest::capture (browsed);
    const auto editedSmooth = browsed.apvts.getParameter ("smooth")->getValue();
    const compat::Run undoRun { 140.0, 7919, true };
    // Compare cold processors: prepareToPlay deliberately retains delay targets
    // from an earlier render, so rendering one instance twice is not a cold null test.
    StutterProcessor editedReference;
    editedReference.nudge (1);
    const auto editedAudio = compat::renderHash (editedReference, undoRun);
    check (browsed.getGrooveInfo().name == "Lean Back" && browsed.getGrooveInfo().edited && editedPattern != factory.getPattern(),
           "a manual edit keeps the factory identity and sets the edited marker");
    browsed.stepGroove (1);
    check (sameGroove (browsed, nextFactory) && auditCompat::parameters (browsed) == auditCompat::parameters (nextFactory),
           "Right from edited Lean Back loads the exact unedited Tar Pit");
    browsed.stepGroove (-1);
    check (sameGroove (browsed, factory) && auditCompat::parameters (browsed) == auditCompat::parameters (factory),
           "Left reloads the saved Lean Back with identical parameter bytes and no edited marker");
    check (browsed.undoPattern() && sameGroove (browsed, nextFactory), "undoing the reload returns to Tar Pit");
    struct HostValue final : juce::AudioProcessorParameter::Listener {
        float value = -1;
        void parameterValueChanged (int, float v) override { value = v; }
        void parameterGestureChanged (int, bool) override {}
    } hostValue;
    browsed.apvts.getParameter ("smooth")->addListener (&hostValue);
    const bool undoneEdit = browsed.undoPattern();
    browsed.apvts.getParameter ("smooth")->removeListener (&hostValue);
    if (auditCompat::parameters (browsed) != editedParameters) {
        juce::MemoryInputStream expected (editedParameters, false);
        for (auto* parameter : browsed.getParameters()) {
            const auto beforeValue = expected.readFloat();
            if (std::bit_cast<std::uint32_t> (parameter->getValue()) != std::bit_cast<std::uint32_t> (beforeValue))
                std::printf ("Undo parameter mismatch: %s expected %.9g got %.9g\n", parameter->getName (64).toRawUTF8(), beforeValue, parameter->getValue());
        }
    }
    check (undoneEdit && browsed.getPattern() == editedPattern && browsed.getGrooveInfo().edited
           && browsed.getGrooveInfo().name == "Lean Back" && auditCompat::parameters (browsed) == editedParameters,
           "a second undo recovers the actual edited Lean Back and its exact parameter bytes");
    check (grooveRecallTest::matches (editedValues, grooveRecallTest::capture (browsed), "edited Lean Back undo"),
           "undo also recovers the exact raw DSP values and groove bytes");
    check (std::bit_cast<std::uint32_t> (hostValue.value) == std::bit_cast<std::uint32_t> (editedSmooth),
           "undo notifies the host with the exact restored value, not its adjacent conversion input");
    check (compat::renderHash (browsed, undoRun) == editedAudio, "undo renders the edited Lean Back bit-identically offline");

    // Exercise the local round-trip correction across the whole factory bank,
    // generated grooves, and a state with every parameter off default.
    juce::Random::getSystemRandom().setSeed (20261117);
    for (int i = 0; i < numFactoryGrooves + 21; ++i) {
        StutterProcessor history;
        if (i < numFactoryGrooves) history.loadFactory (i);
        else if (i < numFactoryGrooves + 20) history.rollNewGroove();
        else for (auto* parameter : history.getParameters())
            parameter->setValueNotifyingHost (parameter->getDefaultValue() > 0.5f ? 0.0f : 1.0f);
        const auto exactBefore = grooveRecallTest::capture (history);
        history.loadFactory ((i + 1) % numFactoryGrooves);
        const auto exactAfter = grooveRecallTest::capture (history);
        const bool undone = history.undoPattern();
        check (grooveRecallTest::matches (exactBefore, grooveRecallTest::capture (history), "bank undo " + juce::String (i)) && undone,
               "bank undo restores exact normalized/raw values and groove identity");
        const bool redone = history.redoPattern();
        check (grooveRecallTest::matches (exactAfter, grooveRecallTest::capture (history), "bank redo " + juce::String (i)) && redone,
               "bank redo restores exact normalized/raw values and groove identity");
    }

    StutterProcessor p;
    check (p.undoCount() == 0 && p.redoCount() == 0 && ! p.undoPattern() && ! p.redoPattern(), "fresh instances have empty volatile history");
    const auto before = p.getPattern();
    p.setCell (2, { Step::ghost, true, 7 });
    const auto clicked = p.getPattern();
    check (p.undoCount() == 1 && p.undoPattern() && p.getPattern() == before && ! p.getGrooveInfo().edited, "one lane click undoes pattern and edited identity");
    check (p.redoPattern() && p.getPattern() == clicked && p.getGrooveInfo().edited, "redo restores every cell field");
    p.beginPatternEdit();
    p.setCell (2, { Step::hit, true, 3 }); p.setCell (4, { Step::ghost, true, 9 }); p.setCell (6, { Step::tie, false, 13 });
    p.endPatternEdit();
    check (p.undoCount() == 2 && p.undoPattern() && p.getPattern() == clicked, "a complete multi-column send drag is one undo step");
    p.nudge (1);
    check (p.redoCount() == 0 && p.undoPattern() && p.getPattern() == clicked, "a new edit clears redo and a nudge is one step");
    const int unchanged = p.undoCount(); p.nudge (16); p.setCell (-1, {});
    check (p.undoCount() == unchanged, "no-op and invalid edits consume no history");

    juce::MemoryBlock prior;
    p.getStateInformation (prior);
    p.loadFactory (22);
    StutterProcessor wanted; wanted.setStateInformation (prior.getData(), (int) prior.getSize());
    check (p.undoPattern() && sameGroove (p, wanted), "preset undo restores all 17 settings, pattern and identity");
    p.rollNewGroove(); const auto rolled = p.getPattern(); const auto identity = p.getGrooveInfo();
    check (p.undoPattern() && sameGroove (p, wanted) && p.redoPattern() && p.getPattern() == rolled
           && p.getGrooveInfo().seed == identity.seed, "NEW GROOVE undo and redo recover the exact composed groove and seed");
    p.getStateInformation (prior);
    StutterProcessor reopened; reopened.setStateInformation (prior.getData(), (int) prior.getSize());
    check (reopened.undoCount() == 0 && reopened.redoCount() == 0 && sameGroove (reopened, p), "state recall has identical settings with no serialized history");
    for (int i = 0; i < 90; ++i) reopened.nudge (1);
    check (reopened.undoCount() == 64, "history retains the last 64 complete edits");
    int undone = 0; while (reopened.undoPattern()) ++undone;
    check (undone == 64 && reopened.redoCount() == 64, "exactly 64 undo operations are available");
    reopened.setStateInformation (prior.getData(), (int) prior.getSize());
    check (reopened.undoCount() == 0 && reopened.redoCount() == 0, "host state replacement clears both histories");

    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("stutter-audit-20261117");
    root.deleteRecursively();
    const auto previous = juce::SystemStats::getEnvironmentVariable ("STUTTER_STEP_PRESET_ROOT", {});
    setenv ("STUTTER_STEP_PRESET_ROOT", root.getFullPathName().toRawUTF8(), 1);
    check (! root.exists() && StutterProcessor::userGrooveFiles().isEmpty() && ! root.exists(), "scanning USER never creates its folder");
    bool opened = false;
    check (vfd::ui::showPresetFolder (root, [&] (const juce::File& f) { opened = f.isDirectory(); return opened; }).wasOk()
           && opened, "explicit Show folder creates the root on first use");
    check (vfd::ui::showPresetFolder (root, [] (const juce::File&) { return false; }).failed(), "failed folder reveal returns an actionable Result");
    {
        StutterProcessor saved;
        check (saved.saveUserGroove ("Keep this draft").wasOk(), "SAVE Return subject saves from factory zero");
        const auto file = root.getChildFile ("Keep this draft.ssgroove");
        juce::MemoryBlock written;
        check (file.loadFileAsData (written) && written == saved.userGrooveBytes(), "SAVE writes the exact live groove bytes before any recall conversion");
        StutterProcessor recalled, preceding;
        check (recalled.loadUserGroove (file), "saved USER expectation loads the exact file through the unchanged preset loader");
        const auto expected = grooveRecallTest::capture (recalled);
        preceding.loadFactory (numFactoryGrooves - 1);
        saved.stepGroove (-1);
        check (grooveRecallTest::matches (grooveRecallTest::capture (preceding), grooveRecallTest::capture (saved), "Left from saved USER"),
               "Left after SAVE starts from the saved identity and loads the last factory groove");
        saved.stepGroove (1);
        check (grooveRecallTest::matches (expected, grooveRecallTest::capture (saved), "Right back to saved USER"),
               "Right back recalls the exact saved file's values, name and folder");
        saved.stepGroove (1);
        check (saved.getGrooveInfo().presetIndex == 0, "Right after saving the sole USER groove wraps to factory zero");
        saved.stepGroove (-1);
        check (grooveRecallTest::matches (expected, grooveRecallTest::capture (saved), "SAVE Return round-trip"),
               "Left after SAVE Return returns the exact saved USER groove");
        file.deleteFile();
    }
    StutterProcessor saver;
    saver.saveUserGroove ("Alpha");
    const auto alpha = root.getChildFile ("Alpha.ssgroove");
    const auto original = alpha.loadFileAsString();
    saver.nudge (1);
    check (saver.saveUserGroove ("Alpha").wasOk() && saver.getGrooveInfo().name == "Alpha 2"
           && alpha.loadFileAsString() == original, "even saving the loaded name defaults to a copy and preserves the favourite");
    const auto nested = root.getChildFile ("Bass").getChildFile ("Alpha.ssgroove");
    nested.getParentDirectory().createDirectory(); alpha.copyFileTo (nested);
    const auto deep = root.getChildFile ("Bass/Deep/Hidden.ssgroove"); deep.getParentDirectory().createDirectory(); alpha.copyFileTo (deep);
    const auto list = StutterProcessor::userGrooveFiles();
    check (list.size() == 3 && list[0] == alpha && list[1].getFileNameWithoutExtension() == "Alpha 2" && list[2] == nested,
           "loose files keep their order, one level of USER folders joins the bank, deeper files stay out");
    saver.loadUserGroove (nested);
    check (saver.userGrooveIndex() == 2 && saver.userGrooveFileFor ("Alpha") == nested, "equal leaf names in different folders retain separate active identities");
    saver.loadFactory (0); saver.undoPattern();
    check (saver.userGrooveIndex() == 2 && saver.userGrooveFileFor ("Alpha") == nested, "undo restores the USER subfolder location");
    saver.lockSwing = true; setParam (saver, "swing", 73);
    saver.loadUserGroove (nested); saver.stepGroove (1); juce::Random random (11); saver.loadRandomGroove (random); saver.rollNewGroove();
    near (saver.apvts.getRawParameterValue ("swing")->load(), 73, .05, "absolute swing lock survives folders, arrows, shuffle and NEW");

    auto backend = vfd::ui::presetFileBackend ([&] (const juce::String& name) { return saver.userGrooveFileFor (name); },
        [&] (const juce::String&) { return saver.userGrooveBytes(); });
    vfd::ui::SaveFlow flow; flow.name = "Alpha"; flow.submit (backend);
    check (flow.stage == vfd::ui::SaveStage::collision && flow.defaultCollisionChoice == vfd::ui::CollisionChoice::copy
           && alpha.loadFileAsString() == original, "collision waits for Replace/copy/Cancel with copy selected");
    flow.choose (vfd::ui::CollisionChoice::cancel, backend);
    check (flow.name == "Alpha" && flow.nameBoxOpen(), "collision Cancel retains the typed name");
    flow.submit (backend); flow.choose (vfd::ui::CollisionChoice::copy, backend);
    check (flow.stage == vfd::ui::SaveStage::saved && flow.savedName == "Alpha 3" && alpha.loadFileAsString() == original,
           "Save a copy skips occupied numbers and verifies bytes");
    vfd::ui::SaveFlow replace; replace.name = "Alpha"; replace.submit (backend); replace.choose (vfd::ui::CollisionChoice::replace, backend);
    juce::MemoryBlock actual; alpha.loadFileAsData (actual);
    check (replace.stage == vfd::ui::SaveStage::saved && actual == saver.userGrooveBytes(), "explicit Replace publishes the unchanged STUTTERGROOVE bytes");
    const auto blocker = root.getChildFile ("blocked"); blocker.replaceWithText ("file");
    auto denied = vfd::ui::presetFileBackend ([&] (const juce::String&) { return blocker.getChildFile ("No.ssgroove"); },
        [&] (const juce::String&) { return saver.userGrooveBytes(); });
    vfd::ui::SaveFlow failed; failed.name = "Keep this draft"; failed.submit (denied);
    check (failed.nameBoxOpen() && failed.name == "Keep this draft" && ! failed.reason.empty(), "failed save keeps the field, exact typing and a readable reason");
    failed.submit (backend);
    check (failed.stage == vfd::ui::SaveStage::saved, "the retained draft succeeds on retry");
    const juce::String longest = juce::String::repeatedString ("A", 48);
    saver.saveUserGroove (longest); saver.saveUserGroove (longest);
    check (saver.getGrooveInfo().name == longest + " 2" && root.getChildFile (longest + " 2.ssgroove").existsAsFile(), "48-character names retain the historical numbered-copy suffix");
    saver.saveUserGroove ("Moved");
    juce::MemoryBlock movedState; saver.getStateInformation (movedState);
    const auto movedFile = root.getChildFile ("Bass/Moved.ssgroove");
    root.getChildFile ("Moved.ssgroove").moveFileTo (movedFile);
    StutterProcessor movedSession; movedSession.setStateInformation (movedState.getData(),(int)movedState.getSize());
    check (movedSession.userGrooveIndex()>=0 && movedSession.userGrooveFileFor ("Moved")==movedFile,
           "old leaf-name state identities recover a uniquely named groove moved to a subfolder");
    root.deleteRecursively();
    if (previous.isNotEmpty()) setenv ("STUTTER_STEP_PRESET_ROOT", previous.toRawUTF8(), 1); else unsetenv ("STUTTER_STEP_PRESET_ROOT");

    vfd::ui::IdlePolicy idle;
    StutterProcessor silent; FakePlayHead head; head.playing = false; silent.setPlayHead (&head); silent.prepareToPlay (48000, 512);
    juce::AudioBuffer<float> block (2,512); juce::MidiBuffer midi;
    for (int i = 0; i < 60; ++i) { block.clear(); silent.processBlock (block,midi); }
    check (silent.audioActivity.seen.load() == 0 && ! idle.markersMoving (silent.audioActivity,vfd::ui::monotonicMs()), "continuous silent callbacks do not wake the display");
    const double position = silent.uiPosition.load();
    check (position > 0, "parking the UI does not stop or reset the DSP free clock");
    head.playing = true; block.clear(); silent.processBlock (block,midi);
    check (idle.markersMoving (silent.audioActivity,vfd::ui::monotonicMs()), "transport alone wakes markers");
    head.playing = false;
    for (int ch=0;ch<2;++ch) for (int i=0;i<512;++i) block.setSample(ch,i,.5f);
    silent.processBlock (block,midi);
    const auto stamp = silent.audioActivity.seen.load()-1;
    check (idle.markersMoving (silent.audioActivity,stamp+249) && ! idle.markersMoving (silent.audioActivity,stamp+250), "signal parks exactly after 250 ms of stopped silence");
    check (silent.peakLeft.consume()>0 && silent.peakLeft.consume()==0, "short hits remain available for the next display sample");
    vfd::ui::FineDrag drag; drag.begin (100,.5);
    near (drag.drag (122,false,220),.6,1e-12,"normal knob sensitivity is retained");
    near (drag.drag (122,true,220),.6,1e-12,"pressing Shift at a stationary pointer cannot jump");
    near (drag.drag (144,true,220),.61,1e-12,"new Shift deltas are exactly ten times finer");
    near (drag.drag (144,false,220),.61,1e-12,"releasing Shift cannot jump");
    near (vfd::ui::wheelDelta (0,1,false),0,0,"wheel movement cannot alter a knob");
}
