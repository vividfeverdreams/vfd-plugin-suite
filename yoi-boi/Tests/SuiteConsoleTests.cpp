#include "Plugin/YoiBoiProcessor.h"
#include "UI/SuiteUiPolicy.h"
#include "VfdPresetFiles.h"
#include "VfdUiKit.h"
#include "BinaryData.h"
#include <set>
namespace yoiboi {
namespace {
struct SuiteTemp {
    juce::File root = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("YOI-BOI-phase2-" + juce::Uuid().toString());
    ~SuiteTemp() { root.deleteRecursively(); }
};
juce::MemoryBlock values(YoiBoiProcessor& p) {
    juce::MemoryBlock result; for (auto* param : p.getParameters()) { const auto v = param->getValue(); result.append(&v, sizeof(v)); } return result;
}
class SuiteConsoleTests final : public juce::UnitTest {
public:
    SuiteConsoleTests() : UnitTest("YOI-BOI phase-2 console policies", "YOI-BOI console") {}
    void runTest() override {
        using namespace vfd::ui;
        beginTest("MOD visibility examples cover motion modes, bar timing and articulation");
        struct ModeExample { int mode; bool sync; int division; float pitch; int consonant; std::array<bool,4> expected; };
        const std::array<ModeExample,16> examples {{
            {0,false,0,  0,0, {false,false,false,false}},
            {0,true, 1,  0,0, {false,false,false,false}},
            {0,true, 3, 12,1, {false,false,true, true }},
            {0,true, 4,  0,0, {false,true, false,false}},
            {1,false,0,  0,0, {true, true, false,false}},
            {1,true, 1, 12,2, {true, true, true, true }},
            {1,true, 4,-12,3, {true, true, true, true }},
            {1,false,4,  0,1, {true, true, false,true }},
            {2,false,4,  0,0, {false,false,false,false}},
            {2,true, 3,  0,0, {false,false,false,false}},
            {2,true, 4,-12,0, {false,true, true, false}},
            {2,false,0, 12,2, {false,false,true, true }},
            {3,false,0,  0,3, {false,false,false,true }},
            {3,true, 1,  0,0, {false,false,false,false}},
            {3,true, 4,  0,1, {false,true, false,true }},
            {3,false,3,-12,0, {false,false,true, false}}
        }};
        for (const auto& example : examples) {
            const auto visible = ui::modVisibility(example.mode, example.sync, example.division, example.pitch, example.consonant);
            expect(visible.syncedTalk == example.expected[0]); expect(visible.meterBars == example.expected[1]);
            expect(visible.pitchTime == example.expected[2]); expect(visible.consonantLevel == example.expected[3]);
        }
        beginTest("Pitch TIME follows the displayed tenth of a semitone without writing the stored value");
        {
            SuiteTemp folder; YoiBoiProcessor p(folder.root);
            auto* pitch = p.parameters().getParameter("pitch_env");
            expect(pitch != nullptr, "pitch_env parameter exists");
            if (!pitch) return;
            for (float semitones : {0.f, .1f, -.1f, 12.f, -12.f, 0.f}) {
                pitch->setValueNotifyingHost(pitch->convertTo0to1(semitones));
                const auto stored = p.parameters().getRawParameterValue("pitch_env")->load();
                const auto before = values(p);
                expectEquals(int(ui::modVisibility(0, false, 0, stored, 0).pitchTime), int(semitones != 0.f),
                    "pitch_env request=" + juce::String(semitones) + ", stored=" + juce::String(stored, 9));
                expect(values(p) == before, "visibility leaves every parameter byte unchanged");
            }
            for (float residue : {-0.049f, -0.00001f, 0.f, 0.00001f, 0.049f})
                expect(!ui::modVisibility(0, false, 0, residue, 0).pitchTime,
                    "TIME hidden for displayed 0.0 ST; actual=" + juce::String(residue, 9));
            for (float visible : {-.1f, -.05f, .05f, .1f})
                expect(ui::modVisibility(0, false, 0, visible, 0).pitchTime,
                    "TIME visible at nonzero displayed pitch; actual=" + juce::String(visible, 9));
        }
        beginTest("Restored hero headers leave separate preset keys at every editor size");
        for (int page = 0; page < 4; ++page) {
            const auto row = ui::presetLayout(page);
            const std::array<juce::Rectangle<int>, 6> cells {row.name, row.dropdown, row.shuffle, row.previous, row.next, row.save};
            expect(row.fits, "header fits the device screen");
            for (float scale : {.9f, 1.f, 1.25f, 1.5f}) {
                const auto transform = juce::AffineTransform::scale(scale).translated(-12*scale, -20*scale);
                const auto screen = juce::Rectangle<float>(96, 108, 681, 295).transformedBy(transform);
                for (size_t i = 0; i < cells.size(); ++i) {
                    const auto cell = cells[i].toFloat().transformedBy(transform);
                    expect(screen.contains(cell), "page=" + juce::String(page) + " zoom=" + juce::String(scale*100) + ": header inside screen");
                    expect(cell.getHeight() >= 27*scale-.001f, "preset hit height retained");
                    for (size_t j = i + 1; j < cells.size(); ++j)
                        expect(!cell.intersects(cells[j].toFloat().transformedBy(transform)), "preset hit rectangles do not overlap");
                }
            }
            expectEquals(row.name.getY(), ui::heroPresetPage(page) ? 132 : 116, "name's original artwork Y");
        }
        beginTest("BEFORE readouts fit their plates as complete number/unit phrases");
        {
            const auto face = juce::Typeface::createSystemTypefaceFor(BinaryData::ChakraPetchSemiBold_ttf, BinaryData::ChakraPetchSemiBold_ttfSize);
            expect(face != nullptr, "embedded Chakra Petch face loads");
            if (!face) return;
            expect(face->getName().contains("Chakra Petch"), "numbers use the plugin face");
            struct Example { const char* phrase; float px, width; };
            for (const auto& example : std::array<Example, 6> {{{"95%",17,100}, {"100%",17,100}, {"1/8 T",17,100},
                {"12000 ms",17,100}, {"-18.0 dB",17,59}, {"1200 ms",17,65}}}) {
                const auto valueFont = juce::Font(juce::FontOptions(face).withHeight(example.px));
                expect(juce::GlyphArrangement::getStringWidth(valueFont, example.phrase) <= example.width,
                    juce::String(example.phrase) + " fits without splitting or shrinking");
                expect(valueFont.getHeight() >= 10, "100% size has a 10 px floor");
            }
            expect(ui::macroValuePx < 21, "knob values are quieter than their 21 px labels");
            const auto heroFace = juce::Typeface::createSystemTypefaceFor(BinaryData::ChakraPetchBoldItalic_ttf, BinaryData::ChakraPetchBoldItalic_ttfSize);
            const auto heroFont = juce::Font(juce::FontOptions(heroFace).withHeight(ui::heroNamePx));
            expectEquals(heroFont.getHeight(), 42.f, "BEFORE hero font height");
            expect(juce::GlyphArrangement::getStringWidth(heroFont, "Tape Bounce II") <= ui::presetLayout(0).name.getWidth(), "approved preset name fits beside new controls");
            const auto modFont = ui::modValueFont();
            const auto bounceFont = juce::Font(juce::FontOptions(face).withHeight(ui::bounceCaptionPx));
            for (const auto& sample : {std::pair{modFont, 8.5f}, std::pair{bounceFont, 10.f}}) {
                juce::GlyphArrangement glyphs; glyphs.addLineOfText(sample.first, "75 MS", 0, 0);
                juce::Path outlines; glyphs.createPath(outlines);
                expect(outlines.getBounds().getHeight() >= sample.second,
                       "visible capital height meets the captured scale, not just the nominal font size");
            }
            juce::GlyphArrangement beforePhrase; beforePhrase.addLineOfText(modFont, "0.0 ST", 0, 0);
            juce::Path beforeInk; beforePhrase.createPath(beforeInk);
            const auto phraseBounds = beforeInk.getBounds();
            logMessage("BEFORE-style MOD 0.0 ST: " + modFont.getTypefacePtr()->getName() + ", bounds " + phraseBounds.toString());
            expect(!modFont.isBold(), "BEFORE MOD values have the original plain/medium weight");
            expect(phraseBounds.getHeight() <= 10.f, "BEFORE 0.0 ST has nine core pixel rows, ten including antialiasing");
            expectWithinAbsoluteError(phraseBounds.getWidth(), 38.f, 2.f, "BEFORE 0.0 ST measured raster width");
            for (const auto* phrase : {"+12.0 ST", "-12.0 ST", "+24.0 ST", "-24.0 ST"})
                expect(juce::GlyphArrangement::getStringWidth(modFont, phrase) <= ui::modPitchBounds().getWidth() - 12,
                       juce::String(phrase) + " retains five-pixel padding inside the inset PITCH label");
            for (const auto* phrase : {"5 MS", "120 MS", "1200 MS", "2000 MS"})
                expect(juce::GlyphArrangement::getStringWidth(modFont, phrase) <= ui::modPitchTimeBounds().getWidth() - 12,
                       juce::String(phrase) + " retains five-pixel padding inside the inset TIME label");
            expect(juce::GlyphArrangement::getStringWidth(modFont, "100%") <= ui::modLevelBounds().getWidth() - 10,
                   "full LEVEL range retains normal pill padding");
            std::set<juce::String> captions;
            for (int variation = 1; variation <= 16; ++variation) {
                const auto name = "Vowel adventure " + juce::String(variation);
                const auto lines = ui::bounceCaptionLines(name, bounceFont, ui::bounceTileWidth - ui::bounceFirstLineInset, ui::bounceTileWidth - 12);
                expectEquals(lines[0], juce::String("VOWEL"), "wrap at the word boundary");
                expectEquals(lines[1], "ADVENTURE " + juce::String(variation), "distinguishing suffix is visible");
                captions.insert(lines[0] + " " + lines[1]);
                const auto layout = ui::bounceCaptionLayout(bounceFont, lines, ui::bounceTileHeight);
                const auto firstInk = ui::captionInk(bounceFont, lines[0]).translated(30, layout.baselines[0]);
                const auto secondInk = ui::captionInk(bounceFont, lines[1]).translated(6, layout.baselines[1]);
                for (float scale : {.9f, 1.f, 1.25f, 1.5f}) {
                    const auto top = firstInk.getY() * scale;
                    const auto bottom = (ui::bounceTileHeight - secondInk.getBottom()) * scale;
                    expect(top >= 6 * scale && bottom >= 6 * scale,
                           "two-line name has at least its six-pixel side inset above and below");
                    expectWithinAbsoluteError(top, bottom, .001f, "visible name block is vertically centred");
                    expect(secondInk.getY() > firstInk.getBottom(), "visible lines remain separate");
                }
            }
            expectEquals(int(captions.size()), 16, "all sixteen captions are distinguishable");
            for (const auto& name : {juce::String("A long vowel adventure with a complete name"), juce::String::repeatedString("W", 80)}) {
                const auto lines = ui::bounceCaptionLines(name, bounceFont, ui::bounceTileWidth - ui::bounceFirstLineInset, ui::bounceTileWidth - 12);
                expect(!lines[0].contains("...") && lines[1].endsWith("..."), "ellipsis appears only at the end of line two");
                expect(juce::GlyphArrangement::getStringWidth(bounceFont, lines[0]) <= ui::bounceTileWidth - ui::bounceFirstLineInset
                       && juce::GlyphArrangement::getStringWidth(bounceFont, lines[1]) <= ui::bounceTileWidth - 12,
                       "long captions fit both lines without shrinking");
            }
            const auto compact = juce::Font(juce::FontOptions(face).withHeight(ui::compactNamePx));
            expectEquals(ui::modPresetHeading("Tape Bounce II", true, compact, 480), juce::String("TAPE BOUNCE II * / MOD"));
            const auto longHeading = ui::modPresetHeading(juce::String::repeatedString("Long vowel name ", 10), true, compact, 480);
            expect(longHeading.endsWith("... * / MOD"), "long names retain the edited marker and page suffix");
            expect(juce::GlyphArrangement::getStringWidth(compact, longHeading) <= 480, "shortened heading fits without shrinking");
            for (const auto& sample : {std::pair{"BAR = METER", 74.f}, std::pair{"SUB RESET", 74.f}, std::pair{"RESET SHAPE", 89.f}}) {
                const auto keyFont = juce::Font(juce::FontOptions(face).withHeight(juce::String(sample.first) == "RESET SHAPE" ? 17.f : 12.f));
                expect(juce::GlyphArrangement::getStringWidth(keyFont, sample.first) <= sample.second,
                       juce::String(sample.first) + " fits even with the MOD lock indicator reserved");
            }
            for (float scale : {.9f, 1.f, 1.25f, 1.5f}) {
                const auto prompt = ui::playPromptBounds().toFloat() * scale;
                const auto playStar = ui::favoriteBounds(0).toFloat() * scale;
                for (const auto& key : {juce::Rectangle<int>(440, 110, 151, 27), ui::presetLayout(0).dropdown,
                                       ui::presetLayout(0).shuffle, ui::presetLayout(0).previous,
                                       ui::presetLayout(0).next, ui::presetLayout(0).save,
                                       ui::favoriteBounds(0), juce::Rectangle<int>(616, 150, 154, 27)})
                    expect(!prompt.intersects(key.toFloat() * scale), "PLAY prompt has its own line clear of every header control");
                expect(playStar.getY() - prompt.getBottom() >= 1.9f * scale, "star hit cell clears the caption line");
                const auto promptFont = juce::Font(juce::FontOptions(face).withHeight(11));
                const auto hintInk = ui::captionInk(promptFont, "CLICK THE MOTION TO SHAPE IT");
                const auto hintBottom = (ui::playPromptBounds().toFloat().getCentreY() + hintInk.getHeight() * .5f) * scale;
                expect(playStar.getY() - hintBottom >= 4 * scale, "visible hint has BEFORE-like space above the star");
                const auto pitch = ui::modPitchBounds().toFloat() * scale;
                const auto pitchTime = ui::modPitchTimeBounds().toFloat() * scale;
                expectWithinAbsoluteError(pitchTime.getX() - pitch.getRight(), 8 * scale, .001f, "PITCH/TIME keep the existing gutter");
                expectWithinAbsoluteError(pitchTime.getRight(), 431 * scale, .001f, "paired fields retain their original row width");
                // BEFORE's -5 px child origin clips less than half a pixel of the shackle.
                const auto lockInk = ui::macroLockGlyph().getBounds().translated(float(ui::macroLockBounds(148).getX()), -5)
                                         .getIntersection({0.f, 0.f, 148.f, 160.f}) * scale;
                expectWithinAbsoluteError(lockInk.getWidth(), 12 * scale, .01f, "BEFORE macro lock body width");
                expect(lockInk.getHeight() >= 19 * scale && lockInk.getHeight() <= 21 * scale,
                       "BEFORE full-height padlock, rather than the ten-pixel caption glyph");
                expect(lockInk.getY() >= 0 && lockInk.getBottom() < 27 * scale,
                       "macro glyph is wholly inside the knob's top-right corner on every page");
                const auto source = ui::shapeSourceBounds().toFloat() * scale;
                const auto lock = ui::shapeLockBounds().toFloat() * scale;
                const auto star = juce::Rectangle<float>(582, 144, 27, 27) * scale;
                expect(!source.intersects(lock) && !source.intersects(star), "SHAPE source clears the pill and star at every size");
                expect(source.getY() >= lock.getBottom() && source.getBottom() <= 179 * scale,
                       "SHAPE source sits beneath MIXED and above the motion canvas");
                expect(lock.getY() >= 137 * scale, "SHAPE pill clears the preset keys");
                const auto note = ui::modRoutingNoteBounds().toFloat() * scale;
                for (const auto& key : {ui::presetLayout(2).dropdown, ui::presetLayout(2).shuffle,
                                       ui::presetLayout(2).previous, ui::presetLayout(2).next, ui::presetLayout(2).save})
                    expect(!note.intersects(key.toFloat() * scale), "routing note clears every preset key");
                expect((note.getBottom() + 13 * scale) <= 365 * scale + .001f, "two routing lines fit above the screen divider");
                const auto burst = ui::modBurstBounds().toFloat() * scale, level = ui::modLevelBounds().toFloat() * scale;
                expect(level.getX() - burst.getRight() >= 7.9f * scale, "BURST and LEVEL have a normal gutter");
                expect(367 * scale - ui::bounceStatusBounds(1).toFloat().getBottom() * scale >= 9.9f * scale,
                       "two-line bounce status has the screen's ten-pixel bottom margin");
                const auto viewport = ui::bounceViewportBounds().toFloat() * scale;
                for (int tile = 0; tile < 16; ++tile) {
                    const auto bounds = ui::bounceTileBounds(tile).toFloat() * scale;
                    expect(bounds.getRight() <= viewport.getWidth() - 8 * scale,
                           "both tile columns fit beside the scrollbar");
                    const auto scroll = (tile / 8) * viewport.getHeight();
                    expect(bounds.getY() - scroll >= 0 && bounds.getBottom() - scroll <= viewport.getHeight() + .001f,
                           "every variation is reachable within two scroll pages");
                }
            }
        }
        beginTest("Fine motion changes gain from the current pointer, including bounds and reversals");
        FineDrag drag; drag.begin(100, .5);
        expectWithinAbsoluteError(drag.drag(125, false), .6, 1.e-12);
        expectWithinAbsoluteError(drag.drag(125, true), .6, 1.e-12);
        expectWithinAbsoluteError(drag.drag(150, true), .61, 1.e-12);
        expectWithinAbsoluteError(drag.drag(150, false), .61, 1.e-12);
        expectWithinAbsoluteError(drag.drag(175, false), .71, 1.e-12);
        expectEquals(drag.drag(1000, false), 1.0);
        expectWithinAbsoluteError(drag.drag(975, false), .9, 1.e-12);
        expectEquals(wheelDelta(.8, .1, false), 0.0); expectEquals(wheelDelta(0, 1, false), 0.0);
        beginTest("Stopped silent callbacks cannot keep markers awake; meter holds hits then reaches zero");
        AudioActivity activity; IdlePolicy idle;
        for (std::uint64_t t = 0; t < 1000; ++t) activity.observe(0, false, t);
        expect(!idle.markersMoving(activity, 999)); expect(!idle.awake(activity, 999));
        activity.observe(.2f, false, 1000); expect(idle.markersMoving(activity, 1249));
        expect(!idle.markersMoving(activity, 1250)); expect(idle.awake(activity, 2499)); expect(!idle.awake(activity, 2500));
        activity.observe(0, true, 3000); expect(idle.markersMoving(activity, 9000));
        activity.observe(0, false, 9001); idle.userInput(9001);
        expect(!idle.markersMoving(activity, 9001)); expect(idle.awake(activity, 10500)); expect(!idle.awake(activity, 10501));
        expectEquals(idle.pollIntervalMs(true), 33); expectEquals(idle.pollIntervalMs(false), 250);
        PeakHold hold; hold.push(.8f); hold.push(.1f); expectEquals(hold.consume(), .8f); expectEquals(hold.consume(), 0.f);
        float meter = ui::settledMeter(.8f, 0); for(int i = 0; i < 100; ++i) meter = ui::settledMeter(0, meter);
        expectEquals(meter, 0.f);
        beginTest("Verified save keeps schema, folders and identity; duplicate defaults to numbered copy");
        {
            SuiteTemp folder; YoiBoiProcessor p(folder.root); auto cb = p.makeEditorCallbacks();
            const auto unchangedSound = values(p); const auto oldName = cb.currentPatchName();
            auto backend = cb.presetSaveBackend("Ideas"); SaveFlow flow;
            flow.name = "   "; flow.submit(backend); expect(flow.nameBoxOpen()); expectEquals(juce::String(flow.reason), juce::String("Enter a preset name"));
            expectEquals(cb.currentPatchName(), oldName);
            flow.name = "Long vowel idea"; flow.submit(backend); expect(flow.stage == SaveStage::saved);
            expect(values(p) == unchangedSound); expectEquals(cb.currentPatchName(), juce::String("Long vowel idea"));
            auto files = folder.root.getChildFile("Ideas").findChildFiles(juce::File::findFiles, false, "*.xml");
            expectEquals(files.size(), 1); const auto original = files[0].loadFileAsString();
            expect(original.contains("YoiBoiPatch"));
            p.parameters().getParameter("mouth")->setValueNotifyingHost(.17f);
            const auto editedSound = values(p);
            expect(!cb.savePresetInFolder("Long vowel idea", "Ideas")); expectEquals(files[0].loadFileAsString(), original);
            SaveFlow collision; collision.name = "Long vowel idea"; collision.submit(backend);
            expect(collision.stage == SaveStage::collision); expect(SaveFlow::defaultCollisionChoice == CollisionChoice::copy);
            collision.choose(CollisionChoice::cancel, backend); expect(collision.nameBoxOpen()); expectEquals(juce::String(collision.name), juce::String("Long vowel idea"));
            collision.submit(backend); collision.choose(CollisionChoice::copy, backend); expect(collision.stage == SaveStage::saved);
            expectEquals(cb.currentPatchName(), juce::String("Long vowel idea 2")); expect(values(p) == editedSound);
            SaveFlow third; third.name = "Long vowel idea"; third.submit(backend); third.choose(CollisionChoice::copy, backend);
            expectEquals(cb.currentPatchName(), juce::String("Long vowel idea 3"));
            SaveFlow replace; replace.name = "Long vowel idea"; replace.submit(backend); replace.choose(CollisionChoice::replace, backend);
            expect(replace.stage == SaveStage::saved); expect(files[0].loadFileAsString() != original);
            expectEquals(folder.root.getChildFile("Ideas").findChildFiles(juce::File::findFiles,false,"*.xml").size(),3);
            YoiBoiProcessor reopened(folder.root); auto other = reopened.makeEditorCallbacks(); for(int i=0;i<6;++i) other.setLock(i,false);
            bool found = false;
            for(const auto& item : other.listPresets()) if(item.name == "Long vowel idea" && item.user) { other.loadPreset(item.id); found=true; }
            expect(found); expect(values(reopened) == editedSound);
            expect(!other.userPresetFolders().isEmpty());
            expectEquals(cb.presetDirectory().getFullPathName(), folder.root.getFullPathName());
        }
        beginTest("Failed save retains typed name/folder, sound, identity and history; retry succeeds");
        {
            SuiteTemp folder; folder.root.createDirectory(); const auto block = folder.root.getChildFile("Blocked"); expect(block.replaceWithText("file"));
            YoiBoiProcessor p(folder.root); auto cb = p.makeEditorCallbacks(); const auto oldName = cb.currentPatchName(); const auto oldSound = values(p); const bool oldUndo = cb.canUndo();
            auto backend = cb.presetSaveBackend("Blocked"); SaveFlow flow; flow.name = "Keep this typing"; flow.submit(backend);
            expect(flow.nameBoxOpen()); expect(!flow.reason.empty()); expectEquals(juce::String(flow.name), juce::String("Keep this typing"));
            expectEquals(cb.currentPatchName(), oldName); expect(values(p) == oldSound); expect(cb.canUndo() == oldUndo);
            expect(block.deleteFile()); flow.submit(backend); expect(flow.stage == SaveStage::saved);
            for (const auto* path : {"..", "a/b", "a\\b", "/tmp"}) {
                const auto before = cb.currentPatchName(); auto invalid = cb.presetSaveBackend(path);
                expect(!invalid.writeAndVerify("Invalid path", false).ok); expectEquals(cb.currentPatchName(), before);
            }
            expect(showPresetFolder(folder.root, [](const juce::File&) { return false; }).failed());
        }
        beginTest("A folder symlink cannot write outside the existing preset root");
        {
            SuiteTemp folder; const auto root=folder.root.getChildFile("Presets"), outside=folder.root.getChildFile("Outside");
            expect(root.createDirectory().wasOk()); expect(outside.createDirectory().wasOk());
            expect(outside.createSymbolicLink(root.getChildFile("Link"), false));
            YoiBoiProcessor p(root); const auto cb=p.makeEditorCallbacks();
            expect(!cb.presetSaveBackend("Link").writeAndVerify("Stay inside",false).ok);
            expect(outside.findChildFiles(juce::File::findFiles,false,"*.xml").isEmpty());
            expect(!cb.savePreset("/"));
        }
        beginTest("Race to create cannot overwrite the winning bytes; long numbered copies stay distinct");
        {
            SuiteTemp folder; YoiBoiProcessor p(folder.root); auto cb = p.makeEditorCallbacks();
            const auto title = juce::String::repeatedString("x",64); auto backend = cb.presetSaveBackend({});
            SaveFlow first; first.name=title.toStdString(); first.submit(backend); expect(first.stage==SaveStage::saved);
            SaveFlow copy; copy.name=title.toStdString(); copy.submit(backend); copy.choose(CollisionChoice::copy,backend);
            expect(copy.stage==SaveStage::saved); expectEquals(cb.currentPatchName().length(),64); expect(cb.currentPatchName().endsWith(" 2"));
            const auto target = folder.root.getChildFile("race.xml"); juce::MemoryBlock a("first",5),b("second",6);
            expect(writePresetVerified(target,a,false).ok); expect(!writePresetVerified(target,b,false).ok);
            juce::MemoryBlock read; target.loadFileAsData(read); expect(read==a);
        }
        beginTest("Non-ASCII (Japanese, Chinese, Korean + emoji) preset roots, folders and names save and reload");
        {
            SuiteTemp folder;
            const auto uniRoot = folder.root.getChildFile(juce::String::fromUTF8(
                "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E_\xE4\xB8\xAD\xE6\x96\x87_\xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4_\xF0\x9F\x8E\xB5\xF0\x9F\x94\xA5"));
            const auto uniFolder = juce::String::fromUTF8(
                "\xE6\x97\xA5\xE6\x9C\xAC_\xE4\xB8\xAD\xE6\x96\x87_\xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4_\xF0\x9F\x8E\xB5");
            const auto uniName = juce::String::fromUTF8(
                "\xE3\x83\xA8\xE3\x82\xA4_\xE9\x9F\xB3\xE8\x89\xB2_\xEB\xB2\xA0\xEC\x9D\xB4\xEC\x8A\xA4_\xF0\x9F\x94\xA5");
            expect(uniRoot.createDirectory().wasOk());
            YoiBoiProcessor p(uniRoot); auto cb = p.makeEditorCallbacks();
            p.parameters().getParameter("mouth")->setValueNotifyingHost(.31f);
            const auto editedSound = values(p);
            auto backend = cb.presetSaveBackend(uniFolder);
            SaveFlow first; first.name = uniName.toStdString(); first.submit(backend);
            expect(first.stage == SaveStage::saved, first.reason);
            const auto files = uniRoot.getChildFile(uniFolder).findChildFiles(juce::File::findFiles, false, "*.xml");
            expectEquals(files.size(), 1);
            SaveFlow dup; dup.name = uniName.toStdString(); dup.submit(backend);
            expect(dup.stage == SaveStage::collision);
            dup.choose(CollisionChoice::copy, backend);
            expect(dup.stage == SaveStage::saved, dup.reason);
            expectEquals(uniRoot.getChildFile(uniFolder).findChildFiles(juce::File::findFiles, false, "*.xml").size(), 2);
            YoiBoiProcessor reopened(uniRoot); auto other = reopened.makeEditorCallbacks();
            for (int i = 0; i < 6; ++i) other.setLock(i, false);
            expect(other.userPresetFolders().contains(uniFolder));
            bool found = false;
            for (const auto& item : other.listPresets())
                if (item.name == uniName && item.user) { other.loadPreset(item.id); found = true; }
            expect(found);
            expect(values(reopened) == editedSound);
        }
        beginTest("All locks keep generation and factory/USER loads absolute, with no empty undo");
        {
            SuiteTemp folder; YoiBoiProcessor p(folder.root); auto cb=p.makeEditorCallbacks(); expect(cb.savePreset("Locked copy"));
            for (int i=0;i<6;++i) cb.setLock(i,true);
            for (auto* param : p.getParameters()) if (auto* named = dynamic_cast<juce::AudioProcessorParameterWithID*>(param)) cb.setParameterLock(named->paramID, true);
            const auto before = values(p); const auto name=cb.currentPatchName(); const auto undo=cb.canUndo();
            cb.newYoi(); expect(values(p)==before); expectEquals(cb.currentPatchName(),name); expect(cb.canUndo()==undo);
            expectEquals(cb.statusText(),juce::String(allLockedMessage));
            std::array<float, parameterCount> lockedValues {};
            for(int i=0;i<parameterCount;++i) lockedValues[static_cast<size_t>(i)] = p.getParameters()[i]->getValue();
            // The five existing FINISH/voicing host parameters have no lock API or UI.
            // Assert every supported lock, including all performance settings, through every recall.
            for (const auto& item:cb.listPresets()) {
                cb.loadPreset(item.id); int checked=0;
                for(int i=0;i<parameterCount;++i) if(cb.isParameterLocked(parameterIds[static_cast<size_t>(i)])) {
                    expectEquals(p.getParameters()[i]->getValue(), lockedValues[static_cast<size_t>(i)], item.name + " / " + parameterIds[static_cast<size_t>(i)]); ++checked;
                }
                expectEquals(checked,42);
            }
        }
    }
};
static SuiteConsoleTests suiteConsoleTests;
} }
