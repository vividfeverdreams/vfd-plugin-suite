#include "StutterEditor.h"
#include "MidiClip.h"
#include "VfdInfo.h"
#include "Tests/HostKeysTest.h"
#include "GrooveRecallTest.h"
#include <iostream>

int runStutterHostKeys();
int runStutterWindowEdges (const juce::File& cropsFolder);

namespace {
juce::Component* findControl (juce::Component& editor, const juce::String& name)
{
    for (auto* c : editor.getChildren())
        if (c->getName() == name || c->getTitle() == name) return c;
    return nullptr;
}
}

int runStutterHostKeys()
{
    if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() == nullptr) {
        std::cout << "host keys: SKIPPED (no display)\n";
        return 0;
    }
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory)
        .getChildFile ("stutter-host-keys-" + juce::String (juce::Time::currentTimeMillis()));
    const auto previousRoot = juce::SystemStats::getEnvironmentVariable ("STUTTER_STEP_PRESET_ROOT", {});
    setenv ("STUTTER_STEP_PRESET_ROOT", root.getFullPathName().toRawUTF8(), 1);
    StutterProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditorAndMakeActive());
    auto* save = dynamic_cast<juce::Button*> (findControl (*editor, "Save groove"));
    juce::TextEditor* field = nullptr;
    for (auto* c : editor->getChildren())
        if (auto* t = dynamic_cast<juce::TextEditor*> (c)) field = t;
    if (save == nullptr || field == nullptr) {
        std::cout << "FAIL: real SAVE controls missing\n";
        return 1;
    }
    const auto art = [&] (float x, float y) {
        const float s = (float) editor->getWidth() / StutterEditor::cropW;
        return juce::Point<int> (juce::roundToInt ((x - StutterEditor::cropX) * s),
                                 juce::roundToInt ((y - StutterEditor::cropY) * s));
    };
    const auto pump = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (60); };
    const auto openField = [&] {
        save->triggerClick(); // the same SAVE button the user clicks; JUCE dispatches the click asynchronously
        pump();
        return field->isVisible() ? field : nullptr;
    };
    const auto displayedPreset = [&] {
        const auto g = proc.getGrooveInfo();
        return g.name + (g.edited ? " *" : "");
    };
    vfd::test::HostKeysProbe probe;
    // The shared round-trip compares saved identities. Reloading a factory
    // groove clears its edited marker; verify that rule explicitly below.
    probe.currentPreset = [&] { return proc.getGrooveInfo().name; };
    probe.blankSpot = art (980, 590);
    // Our only field is SAVE, which SS-1 deliberately retains on shell clicks.
    // Exercise its full typing/focus/close policy below instead of the shared
    // optional dismiss-on-click value-field scenario.
    probe.controlSpots = { art (350, 818), art (222, 530), art (204, 1130), art (866, 1122) };
    int failures = vfd::test::runHostKeys (*editor, probe, std::cout);
    int checks = 0;
    const auto expect = [&] (bool ok, const juce::String& what) {
        ++checks;
        if (! ok) ++failures;
        std::cout << (ok ? "  ok   " : "  FAIL ") << what << '\n';
    };

    juce::Component holder;
    holder.setSize (editor->getWidth(), editor->getHeight());
    holder.addAndMakeVisible (*editor);
    holder.setTopLeftPosition (-6000, -6000);
    holder.addToDesktop (juce::ComponentPeer::windowIsTemporary);
    holder.setVisible (true);
    pump();
    auto* peer = holder.getPeer();
    expect (peer != nullptr && editor->isShowing(), "STUTTER editor regression window opens");
    if (peer != nullptr) {
        const auto press = [&] (int code, juce::ModifierKeys mods = {}) {
            const auto text = code == juce::KeyPress::spaceKey ? juce::juce_wchar (' ')
                : (code >= 'a' && code <= 'z' && ! mods.isCommandDown()) ? juce::juce_wchar (code) : juce::juce_wchar (0);
            const bool used = peer->handleKeyPress (juce::KeyPress (code, mods, text));
            pump();
            return used;
        };
        const auto mouse = [&] (juce::Point<int> at, bool down) {
            peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, at.toFloat(),
                down ? juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier) : juce::ModifierKeys(),
                juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                juce::Time::currentTimeMillis());
        };
        const auto click = [&] (juce::Point<int> at) { mouse (at, true); mouse (at, false); pump(); };
        const auto set = [&] (const char* id, float v) {
            auto* p = proc.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); pump();
        };
        const auto hostKeysReachHost = [&] (const juce::String& when) {
            expect (! press (juce::KeyPress::spaceKey), "space reaches the host " + when);
            expect (! press (juce::KeyPress::returnKey), "Return reaches the host " + when);
            expect (! press ('a'), "letter keys reach the host " + when);
            expect (! press ('z', juce::ModifierKeys::commandModifier), "Cmd-Z reaches the host " + when);
            expect (! press ('z', juce::ModifierKeys (juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier)),
                    "Shift-Cmd-Z reaches the host " + when);
            expect (! press (juce::KeyPress::leftKey, juce::ModifierKeys::commandModifier), "Cmd-arrow reaches the host " + when);
        };
        proc.loadFactory (0);
        const auto factoryBytes = proc.userGrooveBytes();
        const auto factoryArrowRoundTrip = [&] (const juce::String& when) {
            expect (press (juce::KeyPress::rightKey) && proc.getGrooveInfo().presetIndex == 1 && displayedPreset() == "Tar Pit",
                    "Right loads exactly Tar Pit " + when);
            expect (press (juce::KeyPress::leftKey) && proc.getGrooveInfo().presetIndex == 0 && displayedPreset() == "Lean Back"
                    && proc.userGrooveBytes() == factoryBytes, "Left reloads the saved Lean Back, clearing * and restoring its bytes " + when);
        };

        // S-2/S-7: INFO preserves the edited groove and returns focus; browsing
        // afterwards reloads the saved factory version, without the old '*'.
        proc.nudge (1);
        const auto editedBytes = proc.userGrooveBytes();
        expect (displayedPreset() == "Lean Back *", "a real edit marks Lean Back with * before INFO");
        vfd::InfoOverlay* info = nullptr;
        for (auto* c : editor->getChildren())
            if (auto* overlay = dynamic_cast<vfd::InfoOverlay*> (c)) info = overlay;
        expect (info != nullptr, "the real INFO overlay is available for edited-preset recovery");
        if (info != nullptr) {
            info->open (nullptr); pump();
            hostKeysReachHost ("with edited INFO open");
            for (int code : { juce::KeyPress::leftKey, juce::KeyPress::rightKey, juce::KeyPress::upKey, juce::KeyPress::downKey }) press (code);
            expect (info->isVisible() && displayedPreset() == "Lean Back *" && proc.userGrooveBytes() == editedBytes,
                    "INFO keeps every arrow from replacing the edited groove");
            expect (press (juce::KeyPress::escapeKey) && ! info->isVisible()
                    && juce::Component::getCurrentlyFocusedComponent() == editor.get(), "Escape closes INFO and restores editor focus");
            expect (displayedPreset() == "Lean Back *" && proc.userGrooveBytes() == editedBytes, "closing INFO retains the edited marker and groove bytes");
            hostKeysReachHost ("after edited INFO closes");
            factoryArrowRoundTrip ("after edited INFO closes");
        }

        // All four arrows and modifiers.
        click (probe.blankSpot);
        proc.loadFactory (0);
        expect (press (juce::KeyPress::downKey) && proc.getGrooveInfo().presetIndex == 1, "Down loads the next factory groove");
        expect (press (juce::KeyPress::upKey) && proc.getGrooveInfo().presetIndex == 0, "Up loads the previous factory groove");
        for (int modifier : { juce::ModifierKeys::shiftModifier, juce::ModifierKeys::commandModifier,
                              juce::ModifierKeys::altModifier, juce::ModifierKeys::ctrlModifier }) {
            const auto before = proc.getGrooveInfo().name;
            bool used = false;
            for (int code : { juce::KeyPress::leftKey, juce::KeyPress::rightKey, juce::KeyPress::upKey, juce::KeyPress::downKey })
                used = press (code, juce::ModifierKeys (modifier)) || used;
            expect (! used && before == proc.getGrooveInfo().name, "modified arrows reach the host without loading a groove");
        }
        expect (! press (juce::KeyPress::escapeKey), "Escape with nothing open reaches the host");
        click (art (740, 716)); // NEW GROOVE
        const auto rolled = proc.getGrooveInfo().seed;
        expect (! press (juce::KeyPress::returnKey) && proc.getGrooveInfo().seed == rolled, "Return never re-rolls NEW GROOVE after a click");

        // SS-1: SAVE is a retained nonmodal draft, not a dismiss-on-click value
        // field. Losing typing focus releases DAW keys but still blocks browsing.
        proc.loadFactory (0);
        expect (openField() == field && juce::Component::getCurrentlyFocusedComponent() == field
                && juce::Component::getCurrentlyModalComponent() == nullptr, "SAVE opens the real nonmodal field and takes typing focus");
        field->selectAll();
        expect (press (juce::KeyPress::spaceKey) && field->getText() == " ", "a space is typed into the selected SAVE name");
        expect (press (juce::KeyPress::returnKey) && field->isVisible() && field->getText() == " "
                && proc.userGrooveBytes() == factoryBytes, "invalid Return retains the SAVE draft without changing the groove");
        const auto intendedPattern = proc.getPattern();
        const auto intendedName = proc.getGrooveInfo().name;
        click (probe.blankSpot);
        expect (field->isVisible() && field->getText() == " " && ! field->hasKeyboardFocus (true)
                && juce::Component::getCurrentlyFocusedComponent() == editor.get()
                && juce::Component::getCurrentlyModalComponent() == nullptr, "clicking the shell retains SAVE but releases typing focus without a modal field");
        hostKeysReachHost ("after leaving the retained SAVE field");
        field->setText ("The intended groove", false);
        for (int code : { juce::KeyPress::leftKey, juce::KeyPress::rightKey, juce::KeyPress::upKey, juce::KeyPress::downKey })
            expect (press (code) && proc.userGrooveBytes() == factoryBytes && displayedPreset() == "Lean Back",
                    "each plain arrow is consumed without browsing while SAVE remains open");
        for (const auto* name : { "Previous groove", "Next groove", "Random groove", "Grooves", "Preset menu" }) {
            auto* button = dynamic_cast<juce::Button*> (findControl (*editor, name));
            expect (button != nullptr, juce::String (name) + " exists for the naming guard check");
            if (button != nullptr) { click (button->getBounds().getCentre()); button->triggerClick(); pump(); }
        }
        expect (field->isVisible() && field->getText() == "The intended groove" && proc.getPattern() == intendedPattern
                && proc.getGrooveInfo().name == intendedName && juce::Component::getCurrentlyModalComponent() == nullptr,
                "shell, arrows, previous/next, shuffle and both menu openers cannot replace the groove while naming");
        field->grabKeyboardFocus();
        expect (press (juce::KeyPress::escapeKey) && ! field->isVisible()
                && juce::Component::getCurrentlyFocusedComponent() == editor.get()
                && ! root.getChildFile ("The intended groove.ssgroove").exists(), "Escape cancels the retained draft, writes no file and restores editor focus");
        hostKeysReachHost ("after cancelling the retained SAVE field");
        factoryArrowRoundTrip ("after SAVE actually closes");

        // Focus moving outside the plug-in keeps the draft; Return, Escape and OK still work.
        openField();
        field->setText ("Keep this draft", false);
        juce::TextEditor hostField;
        holder.addAndMakeVisible (hostField);
        hostField.setBounds (0, 0, 20, 20);
        hostField.grabKeyboardFocus(); pump();
        expect (field->isVisible() && field->getText() == "Keep this draft", "a window/host focus change preserves the SAVE draft");
        field->grabKeyboardFocus();
        press (juce::KeyPress::returnKey);
        expect (! field->isVisible() && proc.getGrooveInfo().user == "Keep this draft", "Return saves the retained draft to USER");
        const auto savedArrowRoundTrip = [&] (const juce::String& name, const juce::String& when) {
            const auto file = root.getChildFile (name + StutterProcessor::grooveExtension);
            juce::MemoryBlock written;
            expect (file.loadFileAsData (written) && written == proc.userGrooveBytes(), "SAVE writes the exact captured groove bytes " + when);
            // Preset recall applies the existing logarithmic conversion. Compare
            // against the actual saved file's normal load, not pre-load live bytes.
            StutterProcessor saved;
            expect (saved.loadUserGroove (file), "the saved USER file loads independently " + when);
            const auto expected = grooveRecallTest::capture (saved);
            const auto files = StutterProcessor::userGrooveFiles();
            const int index = files.indexOf (file);
            expect (proc.getGrooveInfo().user == name && proc.userGrooveIndex() == index && index >= 0
                    && proc.userGrooveFileFor (name) == file, "SAVE adopts the exact saved name and folder " + when);
            expect (! field->isVisible() && juce::Component::getCurrentlyFocusedComponent() == editor.get()
                    && juce::Component::getCurrentlyModalComponent() == nullptr, "closing SAVE restores editor focus " + when);
            hostKeysReachHost (when);
            StutterProcessor previous;
            if (index > 0) previous.loadUserGroove (files[index - 1]);
            else previous.loadFactory (stutter::numFactoryGrooves - 1);
            const bool leftUsed = press (juce::KeyPress::leftKey);
            expect (grooveRecallTest::matches (grooveRecallTest::capture (previous), grooveRecallTest::capture (proc), "Left from saved identity " + when)
                    && leftUsed, "Left steps from the saved USER identity in factory-to-USER order " + when);
            const bool rightUsed = press (juce::KeyPress::rightKey);
            expect (grooveRecallTest::matches (expected, grooveRecallTest::capture (proc), "Right back to saved USER " + when)
                    && rightUsed, "Right recalls the exact saved USER groove " + when);
            expect (press (juce::KeyPress::rightKey) && proc.getGrooveInfo().presetIndex == 0 && displayedPreset() == "Lean Back",
                    "Right wraps from the saved USER groove to Lean Back " + when);
            const bool returnUsed = press (juce::KeyPress::leftKey);
            expect (grooveRecallTest::matches (expected, grooveRecallTest::capture (proc), "Left returns to saved USER " + when)
                    && returnUsed, "Left returns to the exact saved USER groove " + when);
        };
        savedArrowRoundTrip ("Keep this draft", "after SAVE Return");
        openField(); field->setText ("Must not save", false);
        press (juce::KeyPress::escapeKey);
        expect (! field->isVisible() && ! root.getChildFile ("Must not save.ssgroove").exists(), "Escape cancels SAVE");
        openField(); field->setText ("Saved with OK", false);
        click (save->getBounds().getCentre());
        expect (! field->isVisible() && proc.getGrooveInfo().user == "Saved with OK", "clicking OK saves after the field releases focus");
        savedArrowRoundTrip ("Saved with OK", "after SAVE OK");
        openField(); field->setText ("Cancel on key", false);
        click (art (222, 530));
        expect (! field->isVisible() && ! root.getChildFile ("Cancel on key.ssgroove").exists(), "another key cancels naming");
        proc.loadFactory (stutter::numFactoryGrooves - 1);
        click (probe.blankSpot);
        press (juce::KeyPress::rightKey);
        expect (proc.getGrooveInfo().user == "Keep this draft", "keyboard arrows enter USER in the on-screen list order");
        press (juce::KeyPress::rightKey); press (juce::KeyPress::rightKey);
        expect (proc.getGrooveInfo().presetIndex == 0, "keyboard arrows wrap from the last USER groove to factory zero");
        press (juce::KeyPress::leftKey);
        expect (proc.getGrooveInfo().user == "Saved with OK", "keyboard arrows wrap backward into USER");

        // LOCK longer than the permanent free parameter stays untouched, even across a real drag.
        proc.uiBpm = 120.0; set ("rate", 1); set ("swing", 60); set ("slapLock", 1); // 300 ms
        const auto before = proc.snapshot().slapSeconds();
        const auto time = art (432, 1118);
        mouse (time, true); mouse (time.translated (0, -20), true); mouse (time.translated (0, -20), false); pump();
        expect (proc.snapshot().slapLock && std::abs (proc.snapshot().slapSeconds() - before) < 1.0e-9,
                "a 300 ms TIME drag preserves LOCK and the exact echo time");
        click (probe.blankSpot); // separate the gestures so JUCE cannot read the next mouse-down as a double-click
        set ("rate", 2); // 150 ms fits free TIME
        const auto freeStart = proc.snapshot().slapSeconds();
        mouse (time, true);
        expect (! proc.snapshot().slapLock && std::abs (proc.snapshot().slapSeconds() - freeStart) < 1.0e-6,
                "a representable locked TIME unlocks at the displayed value on mouse-down");
        mouse (time, false); pump();

        // DRAG: a drag hands the groove's MIDI clip to the OS drag; a click alone doesn't, and neither takes focus.
        auto* ss = dynamic_cast<StutterEditor*> (editor.get());
        auto* midi = findControl (*editor, "Drag MIDI");
        expect (ss != nullptr && midi != nullptr && ! midi->getWantsKeyboardFocus(), "the DRAG MIDI key is there and never takes the keyboard");
        if (ss != nullptr && midi != nullptr) {
            juce::Array<juce::File> dragged;
            ss->startExternalDrag = [&dragged] (const juce::File& f) { dragged.add (f); return true; };
            proc.uiBpm = 140.0;
            proc.loadFactory (stutter::factoryIndexOf ("Glass Stairs"));
            click (probe.blankSpot);
            const auto at = midi->getBounds().getCentre();
            click (at);
            expect (dragged.isEmpty(), "a click on DRAG starts no drag");
            click (probe.blankSpot);
            mouse (at, true); mouse (at.translated (24, -30), true); mouse (at.translated (24, -30), false); pump();
            const auto s = proc.snapshot();
            juce::MemoryOutputStream want;
            stutter::makeMidiClip (s.pattern, s.swing, s.length, StutterProcessor::rateBeats (s.rate), s.bpm, "Glass Stairs").writeTo (want, 0);
            juce::MemoryBlock got;
            expect (dragged.size() == 1 && dragged[0].getFileName() == "Glass Stairs.mid" && dragged[0].loadFileAsData (got)
                        && got == want.getMemoryBlock(),
                    "dragging DRAG hands over the groove's MIDI clip, named after it");
            expect (proc.getGrooveInfo().name == "Glass Stairs" && ! proc.getGrooveInfo().edited, "dragging the clip leaves the groove alone");
            expect (! midi->hasKeyboardFocus (true) && ! press (juce::KeyPress::returnKey), "Return after a drag still reaches the host");
            click (probe.blankSpot);
            openField(); field->setText ("Drag cancels", false);
            click (at);
            expect (! field->isVisible() && ! root.getChildFile ("Drag cancels.ssgroove").exists(), "pressing DRAG cancels naming like any other key");
            ss->startExternalDrag = nullptr;
        }
        holder.removeChildComponent (&hostField);

        // 0.5.0: the row under the lane. Every key works with a click, takes no focus, and the host keeps Return.
        click (probe.blankSpot);
        proc.loadFactory (0);
        proc.editLayer = 0;
        pump();
        const auto key = [&] (const char* name) { return findControl (*editor, name); };
        bool allThere = true;
        for (const auto* name : { "Edit gate", "Edit slap", "Nudge earlier", "Nudge later", "Dotted timing", "Triplet timing" }) {
            auto* c = key (name);
            allThere = allThere && c != nullptr && ! c->getWantsKeyboardFocus() && c->isShowing();
        }
        expect (allThere, "GATE, SLAP, both NUDGE keys, DOTTED and TRIPLET are on screen and never take the keyboard");
        if (allThere) {
            const auto centre = [&] (const char* name) { return key (name)->getBounds().getCentre(); };
            const auto start = proc.getPattern();
            click (centre ("Nudge later"));
            expect (proc.getPattern() == stutter::rotated (start, 1) && proc.getGrooveInfo().edited, "NUDGE later moves the groove one step and marks it edited");
            click (centre ("Nudge earlier"));
            expect (proc.getPattern() == start, "NUDGE earlier moves it back");
            expect (! press (juce::KeyPress::returnKey) && ! press (juce::KeyPress::spaceKey), "Return and space still reach the host after NUDGE");
            click (centre ("Dotted timing"));
            expect (juce::roundToInt (proc.apvts.getRawParameterValue ("timing")->load()) == 1, "DOTTED lights dotted timing");
            click (centre ("Triplet timing"));
            expect (juce::roundToInt (proc.apvts.getRawParameterValue ("timing")->load()) == 2, "TRIPLET replaces it: only one is lit");
            click (centre ("Triplet timing"));
            expect (juce::roundToInt (proc.apvts.getRawParameterValue ("timing")->load()) == 0, "clicking the lit key goes back to straight");

            // The lane follows the layer: GATE edits the gate, SLAP edits sends (click toggles, drag sets the amount).
            auto* laneControl = key ("Step lane");
            const auto stepPoint = [&] (int step, float height01) {
                const auto b = laneControl->getBounds().toFloat();
                return juce::Point<float> (b.getX() + b.getWidth() * ((float) step + 0.5f) / 16.0f, b.getY() + b.getHeight() * height01).toInt();
            };
            proc.setPattern (stutter::parsePattern ("X...X...X...X...", "................"));
            click (stepPoint (4, 0.5f));
            expect (proc.getPattern()[4].v == stutter::Step::ghost && ! proc.getPattern()[4].slap, "in GATE a click cycles the step (hit to ghost)");
            click (centre ("Edit slap"));
            expect (proc.editLayer.load() == 1, "SLAP switches the lane to the slap sends");
            const auto gateBefore = stutter::cellsToString (proc.getPattern());
            click (stepPoint (8, 0.5f));
            expect (proc.getPattern()[8].slap && proc.getPattern()[8].send == stutter::fullSend
                        && stutter::cellsToString (proc.getPattern()) == gateBefore, "in SLAP a click sends that step, full, and leaves the gate alone");
            click (stepPoint (8, 0.5f));
            expect (! proc.getPattern()[8].slap, "a second click stops the send");
            click (stepPoint (2, 0.5f));
            expect (! proc.getPattern()[2].slap && stutter::cellsToString (proc.getPattern()) == gateBefore, "a silent step can't send, and stays silent");
            const auto from = stepPoint (12, 0.2f), to = stepPoint (12, 0.62f);
            mouse (from, true); mouse (from.translated (0, 6), true); mouse (to, true); mouse (to, false); pump();
            const auto dragged = proc.getPattern()[12];
            expect (dragged.slap && dragged.send > 4 && dragged.send < 14, "dragging down a column sets a smaller send");
            const auto a = stepPoint (0, 0.15f), b = stepPoint (4, 0.15f);
            mouse (a, true); mouse (a.translated (6, 0), true); mouse (b, true); mouse (b, false); pump();
            expect (proc.getPattern()[0].slap && proc.getPattern()[4].slap && proc.getPattern()[0].send >= 18,
                    "dragging across draws sends on every sounding step it crosses");
            expect (! press (juce::KeyPress::returnKey) && ! press (juce::KeyPress::spaceKey), "Return and space still reach the host after editing sends");
            click (centre ("Edit gate"));
            expect (proc.editLayer.load() == 0, "GATE switches back");
        }
    }
    holder.removeFromDesktop();
    holder.removeChildComponent (editor.get());
    root.deleteRecursively();
    if (previousRoot.isEmpty()) unsetenv ("STUTTER_STEP_PRESET_ROOT");
    else setenv ("STUTTER_STEP_PRESET_ROOT", previousRoot.toRawUTF8(), 1);
    std::cout << "STUTTER EDITOR: " << checks << " checks, " << failures << " total failures (including shared host keys)\n";
    return failures == 0 ? 0 : 1;
}

// The window shows only the device: at every size option, the corner pixels and edge midpoints are enclosure, never
// the background around its rounded outline (0.4.3 left dark wedges in all four corners).
int runStutterWindowEdges (const juce::File& cropsFolder)
{
    StutterProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
    const juce::Colour background { 0xff050d0e };
    int failures = 0, checks = 0;
    const float scales[] { 0.8f, 0.9f, 1.0f, 1.25f, 1.5f }; // the smallest drag size, then the SIZE menu's options
    for (const float scale : scales)
        for (const float pixels : { 1.0f, 2.0f }) {
            editor->setSize (juce::roundToInt (StutterEditor::baseWidth * scale),
                             juce::roundToInt (StutterEditor::baseWidth * scale * StutterEditor::cropH / StutterEditor::cropW));
            const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, pixels);
            const int w = image.getWidth(), h = image.getHeight();
            const juce::Point<int> spots[] { { 0, 0 }, { w - 1, 0 }, { 0, h - 1 }, { w - 1, h - 1 },
                                             { w / 2, 0 }, { w / 2, h - 1 }, { 0, h / 2 }, { w - 1, h / 2 } };
            int bad = 0;
            for (const auto& p : spots) {
                const auto c = image.getPixelAt (p.x, p.y);
                const int distance = std::abs (c.getRed() - background.getRed()) + std::abs (c.getGreen() - background.getGreen())
                                   + std::abs (c.getBlue() - background.getBlue());
                if (distance < 40 || c.getAlpha() < 255) {
                    ++bad;
                    std::cout << "  at " << p.x << "," << p.y << ": " << c.toDisplayString (true) << '\n';
                }
            }
            ++checks;
            failures += bad > 0 ? 1 : 0;
            std::cout << (bad == 0 ? "  ok   " : "  FAIL ") << juce::roundToInt (scale * 100) << "% at " << pixels
                      << "x: corners and edge midpoints show the device (" << w << " x " << h << ")\n";
            if (cropsFolder != juce::File() && std::abs (scale - 1.0f) < 0.01f && pixels > 1.5f) {
                // The four corners, 120 px each, side by side, for the review folder.
                juce::Image crops (juce::Image::RGB, 4 * 120 + 3 * 8, 120, true);
                juce::Graphics g (crops);
                g.fillAll (juce::Colours::white);
                const juce::Point<int> corners[] { { 0, 0 }, { w - 120, 0 }, { 0, h - 120 }, { w - 120, h - 120 } };
                for (int i = 0; i < 4; ++i)
                    g.drawImage (image.getClippedImage ({ corners[i].x, corners[i].y, 120, 120 }), i * 128, 0, 120, 120, 0, 0, 120, 120);
                cropsFolder.createDirectory();
                const auto file = cropsFolder.getChildFile ("corners-after-100.png");
                file.deleteFile();
                juce::FileOutputStream out (file);
                juce::PNGImageFormat().writeImageToStream (crops, out);
            }
        }
    std::cout << "WINDOW EDGES: " << checks << " checks, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}

// Claude only: direct JUCE dispatch and component snapshots; never moves the OS pointer.
int runStutterAudit (const juce::File& shots)
{
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory)
        .getChildFile ("stutter-ui-audit-" + juce::String (juce::Time::currentTimeMillis()));
    const auto priorRoot = juce::SystemStats::getEnvironmentVariable ("STUTTER_STEP_PRESET_ROOT", {});
    setenv ("STUTTER_STEP_PRESET_ROOT", root.getFullPathName().toRawUTF8(), 1);
    StutterProcessor p;
    StutterEditor editor (p);
    int checks = 0, failures = 0;
    const auto expect = [&] (bool ok, const char* why) { ++checks; if (! ok) ++failures; std::cout << (ok ? " ok " : " FAIL ") << why << '\n'; };
    const auto button = [&] (const char* name) { return dynamic_cast<juce::Button*> (findControl (editor, name)); };
    const auto shot = [&] (const juce::String& name, juce::Component& c) {
        if (shots == juce::File()) return;
        shots.createDirectory();
        const auto file = shots.getChildFile (name + ".png"); file.deleteFile();
        juce::FileOutputStream output (file);
        juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, 1), output);
    };
    const auto pixelsEqual = [] (const juce::Image& a, const juce::Image& b) {
        if (a.getWidth()!=b.getWidth() || a.getHeight()!=b.getHeight()) return false;
        for (int y=0;y<a.getHeight();++y) for (int x=0;x<a.getWidth();++x) if (a.getPixelAt(x,y)!=b.getPixelAt(x,y)) return false;
        return true;
    };
    expect (! p.getGrooveInfo().edited, "creating the editor never marks a recalled groove edited");
    expect (p.getParameters().size() == 17, "no new audio parameter or choice was introduced");
    for (float zoom : { .8f, .9f, 1.f, 1.25f, 1.5f }) {
        editor.setSize (juce::roundToInt (660*zoom), juce::roundToInt (660*zoom*StutterEditor::cropH/StutterEditor::cropW));
        editor.timerCallback();
        bool big = true, disjoint = true;
        std::vector<juce::Component*> keys;
        for (auto* c : editor.getChildren()) {
            if (! c->isVisible() || c == editor.infoOverlay.get() || dynamic_cast<juce::TextEditor*> (c)) continue;
            if (dynamic_cast<juce::Button*> (c) || dynamic_cast<juce::Slider*> (c) || c->getName() == "Drag MIDI") {
                const int minimum = juce::roundToInt (27*zoom);
                big = big && c->getWidth() >= minimum && c->getHeight() >= minimum;
                keys.push_back (c);
            }
        }
        for (size_t i=0;i<keys.size();++i) for (size_t j=i+1;j<keys.size();++j)
            disjoint = disjoint && ! keys[i]->getBounds().intersects (keys[j]->getBounds());
        expect (big, "every control hit keeps the audit's 27 px target scaled at every editor size");
        expect (disjoint, "all key/knob hit rectangles are disjoint");
        expect (editor.font (1).getHeight() * (2.f/3.f) >= 10.f, "general text retains its 10 editor px floor; BEFORE screen captions are exempt");
        for (float height : { 11.f, 12.f, 13.f })
            expect (editor.captionFont (height).getTypefacePtr() == editor.semiBold
                    && std::abs (editor.captionFont (height).getHeight() - height) < .001f,
                    "screen captions retain BEFORE's exact 11/12/13 art px Chakra Petch SemiBold without the 10 px floor");
        expect (editor.font (34, true).getTypefacePtr() == editor.boldItalic
                && std::abs (editor.font (34, true).getHeight() - 34.f) < .001f,
                "preset name retains BEFORE's 34 art px Chakra Petch Bold Italic");
        expect (editor.nameEditor.getFont().getTypefacePtr() == editor.boldItalic
                && std::abs (editor.nameEditor.getFont().getHeight() - 30.f * editor.scale()) < .001f,
                "SAVE typing retains BEFORE's 30 art px italic face at the current zoom");
        expect (button ("INFO")->getBounds() == editor.toEditor ({ 485, 1230, 150, 56 }),
                "INFO occupies BEFORE's molded seat instead of the audit's 72 x 27 key");
        expect (editor.skin->getPopupMenuFont().getHeight() == 16.f, "native popup type stays 16 px independently of zoom");
        expect (editor.skin->findColour (juce::TooltipWindow::textColourId).getPerceivedBrightness() > .75f, "restored 14 px tooltip copy keeps the audit's light-on-dark contrast");
        shot ("main-" + juce::String (juce::roundToInt (100*zoom)), editor);
        p.editLayer = 1; shot ("slap-" + juce::String (juce::roundToInt (100*zoom)), editor); p.editLayer = 0;
        editor.infoOverlay->open (editor.infoButton.get());
        expect (editor.infoOverlay->getParentComponent() == &editor && editor.infoOverlay->getTransform().isIdentity(), "INFO lives directly in untransformed editor coordinates");
        editor.infoOverlay->scrollViewport().setViewPosition (0,0);
        shot ("info-top-" + juce::String (juce::roundToInt (100*zoom)), editor);
        editor.infoOverlay->scrollViewport().setViewPosition (0,10000);
        shot ("info-footer-" + juce::String (juce::roundToInt (100*zoom)), editor);
        editor.infoOverlay->dismiss();
    }
    editor.setSize (660,839);
    // Every key has explicit held paint, including keys whose old paint was hover-only.
    for (const auto* name : { "Previous groove", "Next groove", "Random groove", "Save groove", "Rate 1/4", "Edit gate", "Edit slap", "Nudge earlier", "Nudge later", "Dotted timing", "Triplet timing", "SYNC", "UNDO", "REDO", "Lock swing", "Sub safe" }) {
        auto* b = button (name);
        expect (b != nullptr, name);
        if (! b) continue;
        b->setEnabled (true); b->setState (juce::Button::buttonNormal);
        const auto up = b->createComponentSnapshot (b->getLocalBounds());
        b->setState (juce::Button::buttonDown);
        const auto down = b->createComponentSnapshot (b->getLocalBounds());
        expect (! pixelsEqual (up,down), "held key differs immediately from released pixels");
        shot ("held-" + juce::String (name).replaceCharacter ('/','-'), *b);
        b->setState (juce::Button::buttonNormal);
        expect (pixelsEqual (up,b->createComponentSnapshot (b->getLocalBounds())), "release returns immediately to the original cap");
    }
    p.nudge (1); const auto moved = p.getPattern();
    button ("UNDO")->onClick(); expect (p.getPattern()!=moved, "UNDO key recovers the groove");
    button ("REDO")->onClick(); expect (p.getPattern()==moved, "REDO key restores it");
    p.lockSwing = true; editor.timerCallback(); shot ("swing-locked",editor);
    p.lockSwing = false; editor.timerCallback(); shot ("swing-unlocked",editor);

    // Continuous silent blocks change the DSP phase, while the displayed marker and lamp stay parked.
    p.prepareToPlay (48000,512); juce::AudioBuffer<float> buffer (2,512); juce::MidiBuffer midi;
    editor.timerCallback(); const auto parked = editor.displayedPosition;
    for (int i=0;i<40;++i) { buffer.clear(); p.processBlock (buffer,midi); editor.timerCallback(); }
    expect (editor.displayedPosition == parked && editor.ledLevel == 0, "silent callbacks cannot move the playhead or pulse the lamp");
    const auto still = editor.createComponentSnapshot (editor.getLocalBounds());
    for (int i=0;i<40;++i) { buffer.clear(); p.processBlock (buffer,midi); editor.timerCallback(); }
    expect (pixelsEqual (still,editor.createComponentSnapshot (editor.getLocalBounds())), "settled silent snapshots stay pixel-identical");
    p.audioActivity.observe (.5f,false,vfd::ui::monotonicMs()); editor.timerCallback();
    expect (editor.displayedPosition == p.uiPosition.load(), "signal wake samples the current DSP position");

    // Exercise the actual attached gesture class. Artificial JUCE events do not move a pointer.
    auto* swing = dynamic_cast<juce::Slider*> (findControl (editor,"SWING"));
    auto* time = dynamic_cast<juce::Slider*> (findControl (editor,"TIME"));
    expect (swing && time,"real attached SWING and TIME sliders exist");
    if (swing && time) {
        const auto event = [] (juce::Component& c, float y, bool shift) {
            const auto now = juce::Time::getCurrentTime();
            const juce::Point<float> at (c.getWidth()*.5f,y), start (c.getWidth()*.5f,c.getHeight()*.5f);
            return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(),at,
                juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | (shift?juce::ModifierKeys::shiftModifier:0)),
                0,0,0,0,0,&c,&c,now,start,now,1,true);
        };
        p.loadFactory (0); const int history = p.undoCount();
        auto* parameter = p.apvts.getParameter ("swing");
        const float initial = parameter->getValue(); const float y = swing->getHeight()*.5f;
        swing->mouseDown (event (*swing,y,false)); swing->mouseDrag (event (*swing,y-36,false));
        const float normal = parameter->getValue();
        expect (std::abs (normal-initial-.1f)<.005f,"SWING keeps its existing 360 px normal travel");
        swing->mouseDrag (event (*swing,y-36,true));
        expect (parameter->getValue()==normal,"pressing Shift during a real drag never jumps");
        swing->mouseDrag (event (*swing,y-72,true)); const float fine = parameter->getValue();
        expect (std::abs (fine-normal-.01f)<.005f,"real Shift movement is ten times finer");
        swing->mouseDrag (event (*swing,y-72,false));
        expect (parameter->getValue()==fine,"releasing Shift never jumps");
        swing->mouseUp (event (*swing,y-72,false));
        expect (p.undoCount()==history+1 && p.undoPattern() && parameter->getValue()==initial,"the attached manual drag is exactly one undo edit");
        juce::MouseWheelDetails wheel; wheel.deltaY=1;
        const auto beforeWheel = p.snapshot();
        time->mouseWheelMove (event (*time,time->getHeight()*.5f,false),wheel);
        swing->mouseWheelMove (event (*swing,y,false),wheel);
        expect (p.snapshot().slapLock==beforeWheel.slapLock && parameter->getValue()==initial,"wheel events neither edit a knob nor unsync TIME");
        swing->mouseDoubleClick (event (*swing,y,false));
        expect (std::abs (p.apvts.getRawParameterValue ("swing")->load()-60)<.05f,"double-click still resets to the unchanged host default");
    }

    // A failed inline SAVE retains typing and reason, including after clicking the shell.
    const auto blocker = root.getChildFile ("file"); root.createDirectory(); blocker.replaceWithText ("x");
    setenv ("STUTTER_STEP_PRESET_ROOT", blocker.getChildFile ("Presets").getFullPathName().toRawUTF8(),1);
    editor.beginNaming(); editor.nameEditor.setText ("Keep my typed name",false); editor.finishNaming (true);
    expect (editor.naming && editor.nameEditor.getText()=="Keep my typed name" && editor.saveProblem.isNotEmpty(), "save failure retains the typed field and full reason");
    expect (editor.nameEditor.getTooltip()==editor.saveProblem, "full original-case failure text is available on hover");
    shot ("save-failure",editor); editor.finishNaming (false);
    setenv ("STUTTER_STEP_PRESET_ROOT",root.getFullPathName().toRawUTF8(),1);
    p.loadFactory (0); const auto originalSubject = p.getPattern();
    editor.beginNaming(); editor.nameEditor.setText ("Captured subject",false);
    p.loadFactory (1); editor.finishNaming (true);
    StutterProcessor savedSubject;
    expect (savedSubject.loadUserGroove (root.getChildFile ("Captured subject.ssgroove")) && savedSubject.getPattern()==originalSubject
            && p.getGrooveInfo().presetIndex==1,"an external host load cannot change the saved subject or rename the new live groove");
    const auto longName = juce::String::repeatedString ("Long groove ",4).substring (0,48).trim();
    p.saveUserGroove (longName); editor.timerCallback();
    expect (button ("Grooves")->getTooltip().contains (longName), "ellipsized preset names retain the full name/folder tooltip");
    shot ("long-preset-name",editor);

    // Native collision menu: Return selects the default copy. JUCE key dispatch only.
    juce::Component holder;
    holder.setSize (editor.getWidth(),editor.getHeight()); holder.addAndMakeVisible (editor);
    holder.setTopLeftPosition (-6000,-6000); holder.addToDesktop (juce::ComponentPeer::windowIsTemporary); holder.setVisible (true);
    editor.beginNaming(); editor.nameEditor.setText (longName,false); editor.finishNaming (true);
    juce::Component::SafePointer<juce::Component> popup (juce::Component::getCurrentlyModalComponent());
    expect (popup && popup->isOnDesktop() && popup->getParentComponent()==nullptr, "collision menu is native and free floating");
    if (popup) {
        shot ("save-collision-native",*popup);
        if (auto* peer=popup->getPeer()) peer->handleKeyPress (juce::KeyPress (juce::KeyPress::returnKey));
        for (int i=0;i<8;++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    }
    expect (! editor.naming && p.getGrooveInfo().name==longName+" 2", "Return in the collision menu saves a copy by default");
    juce::PopupMenu::dismissAllActiveMenus();
    if (editor.naming) editor.finishNaming (false);
    holder.removeChildComponent (&editor); holder.removeFromDesktop();
    root.deleteRecursively();
    if (priorRoot.isNotEmpty()) setenv ("STUTTER_STEP_PRESET_ROOT",priorRoot.toRawUTF8(),1); else unsetenv ("STUTTER_STEP_PRESET_ROOT");
    std::cout << "UI AUDIT 2026-11-17: " << checks << " checks, " << failures << " failures\n";
    return failures==0?0:1;
}
