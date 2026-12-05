#include "ShiftyEditor.h"
#include "BinaryData.h"
#include "../Dsp/Drive.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <utility>

namespace shifty {
namespace {
// The editor shows exactly the device: this crop sits on the shell's own straight edges in
// Assets/DeviceShell-editor.png (corners tightened to match), so it meets the window on every side.
// That art is baked from DeviceShell-fullbleed.png by Tools/make_editor_shell.py, which adds a
// 70 px band of board under the footer plate for the INFO key.
constexpr int shellX = 57, shellY = 73, shellWidth = 1008, shellHeight = 1247;
constexpr int infoBandHeight = 70;
constexpr int editorHeight = shellHeight + infoBandHeight;
constexpr int baseWidth = 650;
constexpr float startAngle = juce::MathConstants<float>::pi * 1.25f;
constexpr float endAngle = juce::MathConstants<float>::pi * 2.75f;
const juce::Colour ink { 0xff073d2b }, screenText { 0xffd7ffee }, lime { 0xffc3ff62 };
const juce::Colour muted { 0xff9bc2b2 }, mint { 0xffd7f4cd }, neon { 0xff69ff9a };
const juce::Colour screenPanel { 0xff0b3a29 }, screenLine { 0xff398c5b };
// The footer plate is part of the shell art: four bays between engraved dividers at x 341, 524
// and 701, the last ending in the slant beside the speaker grill. Each group sits in its own bay.
const juce::Rectangle<float> motionSwitchBounds {175, 1168, 150, 50};
const juce::Rectangle<float> randomBounds {356, 1139, 154, 58};
const juce::Rectangle<float> locksBounds {543, 1139, 140, 58};
const juce::Rectangle<float> undoBounds {719, 1139, 64, 38};
const juce::Rectangle<float> redoBounds {791, 1139, 64, 38};
const juce::Rectangle<float> bypassBounds {719, 1185, 136, 36};
// OUTPUT is a knob on the board left of INFO (as on ENERGY HARVESTER), in a recessed socket like INFO's,
// with its name and value beside it.
const juce::Point<float> outputKnobCentre {421.0f, 1295.0f};
constexpr float outputSocketRadius = 39.0f, outputArcRadius = 33.0f, outputCapRadius = 26.5f;
const juce::Rectangle<float> outputNameBounds {226, 1262, 144, 26};
const juce::Rectangle<float> outputValueBounds {226, 1288, 144, 34};
// Screen (dark LCD) layout, design coordinates. The screen interior spans x 141..981, y 171..507.
// Five tabs in the moulded pill (x 589..915), each as wide as its name needs.
constexpr int pageCount = 5;
const juce::Rectangle<float> pageTabs[] { {591, 116, 62, 42}, {653, 116, 60, 42}, {713, 116, 60, 42},
                                          {773, 116, 68, 42}, {841, 116, 75, 42} };
const juce::Rectangle<float> engineSelectorBounds {645, 247, 295, 42};
const juce::Rectangle<float> engineLockBounds {596, 247, 42, 42}; // centred between the star and the selector
const juce::Rectangle<float> motionTabBounds {180, 247, 330, 42};
const juce::Rectangle<float> presetFilterBounds[] {{186,251,110,42},{296,251,75,42},{371,251,65,42}};
const juce::Rectangle<float> presetSearchBounds {446, 251, 184, 42};
const juce::Rectangle<float> folderChipBounds {640, 257, 290, 30};
constexpr float presetListTop = 295.0f, presetRowHeight = 36.0f;
constexpr float presetListBottom = presetListTop + 4.0f * presetRowHeight;
// The row ends at the engine pill's right edge, mirroring the name's left glass inset.
const juce::Rectangle<float> favoriteStarBounds {898, 202, 42, 42};
const juce::Rectangle<float> lowLatencyBounds {300, 254, 180, 40};
const juce::Rectangle<float> vowelSwitchBounds {300, 316, 180, 40};
const juce::Rectangle<float> voiceSetBounds {300, 330, 300, 42};
const juce::Rectangle<float> mouthVoiceSetBounds {300, 396, 300, 40};
const juce::Rectangle<float> latestButtonBounds {540, 398, 380, 56};
const juce::Rectangle<float> originalVowelBounds {300, 406, 170, 40};
const juce::Rectangle<float> saveFolderPickBounds {728, 357, 112, 40};
const juce::Rectangle<float> lfoCells[] { {170, 441, 160, 42}, {330, 441, 190, 42}, {520, 441, 180, 42},
                                          {700, 441, 130, 42}, {830, 441, 121, 42} };
const juce::Rectangle<float> yoiCells[] { {170, 416, 180, 55}, {350, 416, 140, 55}, {490, 416, 140, 55},
                                          {630, 416, 170, 55}, {800, 416, 151, 55} };
const juce::Rectangle<float> envCells[] { {170, 416, 270, 55}, {440, 416, 260, 55}, {700, 416, 251, 55} };
// DRIVE page: the model selector and its curve on the left; SMASH's detail on the right.
const juce::Rectangle<float> driveModelBounds {290, 256, 310, 40};
const juce::Rectangle<float> driveCurveBounds {196, 316, 140, 140};
const juce::Point<float> smashTimeCentre {722.0f, 414.0f}, smashBalanceCentre {872.0f, 414.0f};
constexpr float smashDetailRadius = 28.0f;
// The strip: SMASH (the finisher's amount) at its right end, after the meters, on every page.
const juce::Point<float> stripSmashCentre {934.0f, 1057.0f};
constexpr float stripSmashRadius = 31.0f;
const juce::Rectangle<float> stripSmashLabelBounds {814, 1015, 86, 32};
const juce::Rectangle<float> stripSmashValueBounds {808, 1050, 92, 36};
constexpr int meterSegments = 15;
constexpr float meterStart = 512.0f;
const char* const driveModelNames[] { "SOFT", "TAPE", "TUBE", "FUZZ" };
const char* const driveModelMenuNames[] { "Soft (the 0.5 drive)", "Tape", "Tube", "Fuzz" };

/** The design-space control each screen dropdown hangs from. */
juce::Rectangle<float> menuAnchor(const juce::String& menu) {
    if (menu == "shape") return lfoCells[0];
    if (menu == "rate") return lfoCells[1];
    if (menu == "target") return lfoCells[4];
    if (menu == "yoiFrom") return yoiCells[1];
    if (menu == "yoiTo") return yoiCells[2];
    if (menu == "folder") return folderChipBounds;
    if (menu == "saveFolder") return saveFolderPickBounds;
    jassertfalse;
    return {};
}

/** The editor draws every control; this slider only handles the mouse. Knobs drag up, value
    strips drag up or right, and both are relative: a click never moves the value, and Shift
    drags 10x finer (it can be pressed or released mid-drag). The vowel bar follows the mouse
    along its drawn track instead. */
class InvisibleSlider final : public juce::Slider {
public:
    enum class Drag { knob, strip, track };

    void setDrag(Drag mode, int pixelsForFullRange, juce::Range<double> trackFraction = {0.0, 1.0}) {
        drag = mode;
        track = trackFraction;
        // Rotary drag styles never jump to the click inside Slider::mouseDown; the drag itself is ours.
        setSliderStyle(mode == Drag::knob ? juce::Slider::RotaryVerticalDrag
                                          : juce::Slider::RotaryHorizontalVerticalDrag);
        setMouseDragSensitivity(pixelsForFullRange);
    }
    void paint(juce::Graphics&) override {}
    void mouseDown(const juce::MouseEvent& e) override {
        contextClick = e.mods.isPopupMenu() && static_cast<bool>(onContextMenu);
        if (contextClick) { onContextMenu(); return; }
        // Alt-click resets to the default (Slider's single-click modifier); no drag follows it.
        dragging = isEnabled() && !e.mods.isAltDown();
        juce::Slider::mouseDown(e); // begins the host gesture
        if (dragging && drag == Drag::track) followTrack(e.position.x);
        fineDrag.begin(axis(e.position),valueToProportionOfLength(getValue()));
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (contextClick || !dragging) return;
        const double pixels=drag==Drag::track?getWidth()*track.getLength():getMouseDragSensitivity();
        const auto proportion=fineDrag.drag(axis(e.position),e.mods.isShiftDown(),pixels);
        setValue(proportionOfLengthToValue(proportion),juce::sendNotificationSync);
    }
    void mouseUp(const juce::MouseEvent& e) override {
        if (!contextClick) juce::Slider::mouseUp(e);
        contextClick = false;
        dragging = false;
    }
    std::function<void()> onContextMenu;
private:
    void followTrack(float x) {
        const double fraction = getWidth() > 0 ? x / static_cast<double>(getWidth()) : 0.0;
        const double proportion = (fraction - track.getStart()) / juce::jmax(0.01, track.getLength());
        setValue(proportionOfLengthToValue(juce::jlimit(0.0, 1.0, proportion)), juce::sendNotificationSync);
    }
    Drag drag = Drag::knob;
    juce::Range<double> track {0.0, 1.0};
    double axis(juce::Point<float> p) const noexcept { return drag==Drag::track?p.x:drag==Drag::knob?-p.y:p.x-p.y; }
    vfd::ui::FineDrag fineDrag;
    bool contextClick = false;
    bool dragging = false;
};

class InvisibleToggle final : public juce::ToggleButton {
public:
    void paintButton(juce::Graphics&, bool, bool) override {}
    void mouseDown(const juce::MouseEvent& e) override {
        contextClick = e.mods.isPopupMenu() && static_cast<bool>(onContextMenu);
        if (contextClick) onContextMenu();
        else juce::ToggleButton::mouseDown(e);
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (!contextClick) juce::ToggleButton::mouseDrag(e);
    }
    void mouseUp(const juce::MouseEvent& e) override {
        if (!contextClick) juce::ToggleButton::mouseUp(e);
        contextClick = false;
    }
    std::function<void()> onContextMenu;
private:
    bool contextClick = false;
};

class InvisibleAction final : public juce::TextButton {
public:
    InvisibleAction() { setWantsKeyboardFocus(false); onStateChange = [this] { if (auto* p = getParentComponent()) p->repaint(getBounds()); }; }
    void paintButton(juce::Graphics&, bool, bool) override {}
    std::function<void()> onContextMenu;
    void mouseDown(const juce::MouseEvent& e) override {
        context=e.mods.isPopupMenu() && static_cast<bool>(onContextMenu);
        if(context)onContextMenu();else juce::TextButton::mouseDown(e);
    }
    void mouseUp(const juce::MouseEvent& e) override {if(!context)juce::TextButton::mouseUp(e);context=false;}
private:
    bool context=false;
};

class ValueLabel final : public juce::Label {
public:
    ValueLabel(juce::Slider& s, bool shouldForwardDrag)
        : slider(s), dragThrough(shouldForwardDrag) {}
    /** Values printed straight on the board get a dark drop shadow so they read over the circuitry. */
    bool shadowed = false;
    /** A drag on the value moves its control (as it did before OUTPUT had a knob). */
    void setDragThrough(bool forward) noexcept { dragThrough = forward; }
    void paint(juce::Graphics& g) override {
        if (!shadowed || isBeingEdited()) { juce::Label::paint(g); return; }
        const auto area = getBorderSize().subtractedFrom(getLocalBounds()).toFloat();
        const float offset = juce::jmax(1.0f, getFont().getHeight() * 0.06f);
        g.setFont(getFont());
        g.setColour(juce::Colour(0xff031a11).withAlpha(0.75f));
        g.drawText(getText(), area.translated(0.0f, offset), getJustificationType(), true);
        g.setColour(findColour(textColourId));
        g.drawText(getText(), area, getJustificationType(), true);
    }
    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) {
            slider.mouseDown(e.getEventRelativeTo(&slider));
        } else if (dragThrough && e.getNumberOfClicks() == 1) {
            forwarding = true;
            slider.mouseDown(e.getEventRelativeTo(&slider));
        } else juce::Label::mouseDown(e);
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (forwarding) slider.mouseDrag(e.getEventRelativeTo(&slider));
        else juce::Label::mouseDrag(e);
    }
    void mouseUp(const juce::MouseEvent& e) override {
        if (forwarding) slider.mouseUp(e.getEventRelativeTo(&slider));
        else juce::Label::mouseUp(e);
        forwarding = false;
    }
private:
    juce::Slider& slider;
    bool dragThrough = false;
    bool forwarding = false;
};

juce::Rectangle<float> knobLockBounds(const juce::String& id) {
    if (id == "shift") return {451, 547, 42, 44};
    if (id == "focus") return {711, 531, 42, 42};
    if (id == "bite") return {898, 531, 42, 42};
    if (id == "drive") return {711, 754, 42, 42};
    if (id == "mix") return {898, 754, 42, 42};
    return {};
}

void drawPadlock(juce::Graphics& g, juce::Rectangle<float> bounds,
                 bool locked, juce::Colour colour, juce::Colour keyhole = mint) {
    juce::ignoreUnused(keyhole);
    const float artPerEditor = 1008.0f / 650.0f;
    vfd::ui::drawPadlock(g, bounds.getCentre() - juce::Point<float>(5,5) * artPerEditor,
                         locked, colour, artPerEditor);
}

// The common board painter uses BEFORE's outlined body, stroke and seats;
// screen locks use the separate shared glyph above. Keep locked-only visibility
// and the larger 17 November hit targets.
void drawKnobPadlock(juce::Graphics& g, const juce::String& id, bool locked) {
    if (!locked) return;
    juce::Rectangle<float> bounds;
    if (id == "shift") bounds = {451, 547, 40, 44};
    else if (id == "focus") bounds = {711, 538, 34, 40};
    else if (id == "bite") bounds = {898, 538, 34, 40};
    else if (id == "drive") bounds = {711, 761, 34, 40};
    else if (id == "mix") bounds = {898, 761, 34, 40};
    else return;
    const auto box = bounds.withSizeKeepingCentre(20.0f, 17.0f).translated(0, 5.0f);
    g.setColour(ink.withAlpha(0.65f));
    g.drawRoundedRectangle(box, 3.0f, 2.3f);
    juce::Path shackle;
    const auto x = box.getX() + 4.0f;
    const auto y = box.getY();
    shackle.startNewSubPath(x, y + 1.0f);
    shackle.lineTo(x, y - 5.0f);
    shackle.cubicTo(x, y - 13.0f, x + 12.0f, y - 13.0f, x + 12.0f, y - 5.0f);
    shackle.lineTo(x + 12.0f, y + 1.0f);
    g.strokePath(shackle, juce::PathStrokeType(2.5f,
                   juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::String vowelLabel(float position) {
    const float p = juce::jlimit(0.0f, 4.0f, position);
    const int nearest = juce::roundToInt(p);
    if (std::abs(p - static_cast<float>(nearest)) < 0.15f) return vowelName(nearest);
    const int lower = static_cast<int>(std::floor(p));
    return juce::String(vowelName(lower)) + "-" + vowelName(juce::jmin(4, lower + 1));
}

bool isPercentage(const juce::String& id) {
    return id == "focus" || id == "bite" || id == "drive" || id == "mix" || id == "character"
        || id == "talk" || id == "yoiAmount" || id == "envAmount" || id == "smash";
}

/** SMASH TIME: 0..1 is 0.25x .. 4x the standard attack and release. */
float smashTimeFactor(float value) { return shifty::Finisher::timeFactor(value); }

bool isTime(const juce::String& id) { return id == "envAttack" || id == "envRelease" || id == "yoiTime"; }
bool isHertz(const juce::String& id) { return id == "subCut" || id == "motionFreeHz"; }
bool isSemitones(const juce::String& id) { return id == "shift" || id == "motionDepth" || id == "yoiShift"; }

/** What a value box takes, for its tooltip. */
juce::String typingHint(const juce::String& id) {
    if (isTime(id)) return " in ms, or with a unit (250 ms, 0.5 s)";
    if (id == "vowelMorph") return ": OO, OH, AH, EH or EE";
    if (isPercentage(id)) return " in %";
    if (isHertz(id)) return " in Hz";
    if (isSemitones(id)) return " in semitones";
    if (id == "output") return " in dB";
    if (id == "smashTime") return " as a speed, 0.25x to 4x (2x is twice as slow)";
    if (id == "smashBalance") return ": UP, DOWN or BOTH, or a percentage (negative favours DOWN)";
    return {};
}

/** The folder a typed name saves into: one level, no separators, no leading dots (as the processor does). */
juce::String cleanFolderName(const juce::String& typed) {
    auto folder = juce::File::createLegalFileName(typed.trim());
    while (folder.startsWithChar('.')) folder = folder.substring(1).trimStart();
    return folder;
}

juce::String formatValue(const juce::String& id, float value) {
    if (std::abs(value) < 0.0001f) value = 0.0f;
    if (id == "shift") return juce::String(value, 1) + " st";
    if (id == "subCut") return juce::String(juce::roundToInt(value)) + " Hz";
    if (id == "output") return juce::String(value, 1) + " dB";
    if (id == "motionDepth") return juce::String(value, 1) + " st";
    if (id == "motionFreeHz") return juce::String(value, 2) + " Hz";
    if (id == "vowelMorph") return vowelLabel(value);
    if (id == "envAmount") return (value > 0.0f ? "+" : "") + juce::String(juce::roundToInt(value * 100.0f)) + "%";
    if (id == "envAttack") return (value < 10.0f ? juce::String(value, 1) : juce::String(juce::roundToInt(value))) + " ms";
    if (id == "envRelease" || id == "yoiTime") return juce::String(juce::roundToInt(value)) + " ms";
    if (id == "yoiShift") return (value > 0.0f ? "+" : "") + juce::String(value, 1) + " st";
    if (id == "smash" && value < 0.0005f) return "OFF";
    if (id == "smashTime") {
        const float factor = smashTimeFactor(value);
        return juce::String(factor, factor < 0.995f ? 2 : 1) + "x";
    }
    if (id == "smashBalance") {
        const int percent = juce::roundToInt(std::abs(value) * 100.0f);
        if (percent == 0) return "BOTH";
        return (value < 0.0f ? "DOWN +" : "UP +") + juce::String(percent);
    }
    return juce::String(juce::roundToInt(value * 100.0f)) + "%";
}

float waveform(double cycles, int shape) noexcept {
    const auto phase = cycles - std::floor(cycles);
    switch (shape) {
        case 1: return (float) (1.0 - 4.0 * std::abs(phase - 0.5));
        case 2: return (float) (2.0 * phase - 1.0);
        case 3: return (float) (1.0 - 2.0 * phase);
        default: return (float) std::sin(juce::MathConstants<double>::twoPi * phase);
    }
}

void drawFavoriteStar(juce::Graphics& g, juce::Point<float> centre,
                      float radius, bool filled, juce::Colour colour) {
    juce::Path star;
    for (int point = 0; point < 10; ++point) {
        const float angle = -juce::MathConstants<float>::halfPi
                          + point * juce::MathConstants<float>::pi / 5.0f;
        const float r = point % 2 == 0 ? radius : radius * 0.46f;
        const float x = centre.x + std::cos(angle) * r;
        const float y = centre.y + std::sin(angle) * r;
        if (point == 0) star.startNewSubPath(x, y);
        else star.lineTo(x, y);
    }
    star.closeSubPath();
    g.setColour(colour);
    if (filled) g.fillPath(star);
    else g.strokePath(star, juce::PathStrokeType(2.4f,
                                                juce::PathStrokeType::mitered,
                                                juce::PathStrokeType::rounded));
}

const char* engineName(EngineMode mode) {
    switch (mode) {
        case EngineMode::talk: return "TALK";
        case EngineMode::mouth: return "MOUTH";
        case EngineMode::classic: return "CLASSIC";
        case EngineMode::original: break;
    }
    return "CLASSIC 0.4";
}

juce::String latencyText(EngineMode mode, bool lowLatency, double sampleRate) {
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int samples = ShiftyProcessor::latencyFor(mode, lowLatency, rate);
    return "LATENCY " + juce::String(juce::roundToInt(1000.0 * samples / rate)) + " MS";
}
} // namespace

struct ShiftyEditor::Control {
    juce::String id;
    juce::Rectangle<float> hit, value;
    bool darkText = true;
    std::unique_ptr<InvisibleSlider> slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    std::unique_ptr<ValueLabel> label;
    std::unique_ptr<InvisibleAction> lockButton;
};

struct ShiftyEditor::Switch {
    juce::String id;
    juce::Rectangle<float> hit;
    std::unique_ptr<InvisibleToggle> button;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};

struct ShiftyEditor::PresetItem {
    juce::String name;
    int factoryIndex = -1;
    juce::File file;
    juce::String folder; // factory folder, or "User" / "User/<folder>"
};

juce::Point<int> ShiftyEditor::sizeFor(double scale) {
    const int width = juce::roundToInt(baseWidth * scale);
    return { width, juce::roundToInt(baseWidth * scale * editorHeight / shellWidth) };
}

std::vector<double> ShiftyEditor::sizesFitting(juce::Rectangle<int> userArea) {
    std::vector<double> result;
    for (const double scale : sizeChoices)
        if(userArea.isEmpty() || vfd::ui::sizeFits(sizeFor(1.0),static_cast<float>(scale),userArea))result.push_back(scale);
    return result;
}

juce::String ShiftyEditor::displayNameFor(const juce::String& id) {
    static const std::pair<const char*, const char*> names[] {
        {"shift", "Shift"}, {"focus", "Focus"}, {"bite", "Bite"}, {"drive", "Drive"}, {"mix", "Mix"},
        {"subCut", "Sub Safe frequency"}, {"output", "Output"}, {"motionDepth", "LFO depth"},
        {"motionFreeHz", "LFO rate"}, {"envAmount", "Envelope amount"}, {"envAttack", "Envelope attack"},
        {"envRelease", "Envelope release"}, {"yoiAmount", "YOI amount"}, {"yoiTime", "YOI sweep time"},
        {"yoiShift", "YOI shift"}, {"vowelMorph", "Vowel"}, {"character", "Character"}, {"talk", "Talk"},
        {"smash", "Smash"}, {"smashTime", "Smash time"}, {"smashBalance", "Smash up/down"}, {"driveModel", "Drive model"} };
    for (const auto& [key, name] : names)
        if (id == key) return name;
    return id;
}

std::optional<double> ShiftyEditor::parseTypedValue(const juce::String& id, const juce::String& typed) {
    // Spaces and case don't matter ("1 s" = "1S"), and a decimal comma reads as a point.
    const auto text = typed.toLowerCase().removeCharacters(" \t").replaceCharacter(',', '.');
    if (text.isEmpty()) return std::nullopt;
    if (id == "smashBalance") {
        if (text == "both" || text == "even") return 0.0;
        if (text == "up") return 1.0;
        if (text == "down" || text == "dn") return -1.0;
        // "UP +40" / "DOWN +40", as the value box shows them.
        if (text.startsWith("up")) return juce::jlimit(0.0, 1.0, text.substring(2).trimCharactersAtStart("+").getDoubleValue() / 100.0);
        if (text.startsWith("down")) return -juce::jlimit(0.0, 1.0, text.substring(4).trimCharactersAtStart("+").getDoubleValue() / 100.0);
    }
    if (id == "smashTime") {
        const auto number = text.trimCharactersAtStart("x").trimCharactersAtEnd("x");
        if (number.isEmpty() || (!juce::CharacterFunctions::isDigit(number[0]) && number[0] != '.')) return std::nullopt;
        const double factor = juce::jlimit(0.25, 4.0, number.getDoubleValue());
        return juce::jlimit(0.0, 1.0, 0.5 * (std::log(factor) / std::log(4.0) + 1.0));
    }
    if (id == "vowelMorph") {
        const auto vowelIndex = [](const juce::String& name) {
            for (int v = 0; v <= 4; ++v)
                if (name.equalsIgnoreCase(vowelName(v))) return v;
            return -1;
        };
        if (const int v = vowelIndex(text); v >= 0) return static_cast<double>(v);
        const int from = vowelIndex(text.upToFirstOccurrenceOf("-", false, false));
        const int to = vowelIndex(text.fromFirstOccurrenceOf("-", false, false));
        if (from >= 0 && to >= 0) return 0.5 * (from + to); // "AH-EH", as the value box shows a morph
    }
    // A number (a sign, digits, one point), then its unit.
    int end = text[0] == '+' || text[0] == '-' ? 1 : 0;
    int digits = 0;
    bool point = false;
    for (; end < text.length(); ++end) {
        const auto c = text[end];
        if (juce::CharacterFunctions::isDigit(c)) ++digits;
        else if (c == '.' && !point) point = true;
        else break;
    }
    if (digits == 0) return std::nullopt;
    const double value = text.substring(0, end).getDoubleValue();
    const auto unit = text.substring(end);
    const auto unitIs = [&unit](std::initializer_list<const char*> spellings) {
        for (const auto* spelling : spellings)
            if (unit == spelling) return true;
        return false;
    };
    const auto when = [value](bool accepted, double scale = 1.0) {
        return accepted ? std::optional<double>(value * scale) : std::nullopt;
    };
    if (isTime(id)) {
        if (unitIs({"s", "sec", "secs", "second", "seconds"})) return value * 1000.0;
        return when(unitIs({"", "ms", "msec", "msecs", "millisecond", "milliseconds"}));
    }
    if (isPercentage(id)) return when(unitIs({"", "%"}), 0.01);
    if (isHertz(id)) {
        if (unitIs({"khz", "k"})) return value * 1000.0;
        return when(unitIs({"", "hz"}));
    }
    if (isSemitones(id)) return when(unitIs({"", "st", "semi", "semis", "semitone", "semitones"}));
    if (id == "output") return when(unitIs({"", "db"}));
    if (id == "smashBalance") return when(unitIs({"", "%"}), 0.01);
    return when(unit.isEmpty());
}

ShiftyEditor::ShiftyEditor(ShiftyProcessor& p)
    : juce::AudioProcessorEditor(p), plugin(p),
      shell(juce::ImageCache::getFromMemory(BinaryData::DeviceShelleditor_png,
                                            BinaryData::DeviceShelleditor_pngSize)),
      glowMask(juce::ImageCache::getFromMemory(BinaryData::ShellGlow_png, BinaryData::ShellGlow_pngSize)),
      normalTypeface(juce::Typeface::createSystemTypefaceFor(
          BinaryData::ChakraPetchSemiBold_ttf, BinaryData::ChakraPetchSemiBold_ttfSize)),
      displayTypeface(juce::Typeface::createSystemTypefaceFor(
          BinaryData::ChakraPetchBoldItalic_ttf, BinaryData::ChakraPetchBoldItalic_ttfSize)) {
    setOpaque(true);
    menuLook = std::make_shared<vfd::ui::MenuLookAndFeel>(juce::Colour(0xff09281d), lime, normalTypeface);
    setLookAndFeel(menuLook.get());
    tooltips = std::make_unique<vfd::ui::Tooltips>(*menuLook);
    // The editor itself takes the keyboard (for the preset arrows) when clicked; no control does (hostKeys).
    live = plugin.display();

    addControl("shift", {196, 606, 310, 285}, {245, 896, 220, 70}, true, true);
    addControl("focus", {576, 575, 144, 142}, {585, 706, 125, 45}, true, true);
    addControl("bite", {778, 575, 144, 142}, {790, 706, 125, 45}, true, true);
    addControl("drive", {576, 798, 144, 142}, {585, 927, 125, 45}, true, true);
    addControl("mix", {778, 798, 144, 142}, {790, 927, 125, 45}, true, true);
    addControl("subCut", {296, 1042, 120, 60}, {296, 1043, 125, 62}, false, false);
    addControl("output", juce::Rectangle<float>(2.0f * outputSocketRadius, 2.0f * outputSocketRadius).withCentre(outputKnobCentre),
               outputValueBounds, true, false, false);
    control("output")->label->setJustificationType(juce::Justification::centredRight);
    control("output")->label->shadowed = true;
    control("output")->label->setDragThrough(true);
    // MOTION page, LFO strip
    addControl("motionDepth", {525, 441, 170, 42}, {592, 441, 103, 42}, false, false);
    addControl("motionFreeHz", {335, 441, 180, 42}, {398, 441, 117, 42}, false, false);
    // MOTION page, ENV and YOI strips
    addControl("envAmount", {175, 418, 260, 52}, {300, 421, 130, 48}, false, false, false);
    addControl("envAttack", {445, 418, 250, 52}, {560, 421, 130, 48}, false, false, false);
    addControl("envRelease", {705, 418, 240, 52}, {820, 421, 125, 48}, false, false, false);
    addControl("yoiAmount", {172, 418, 176, 52}, {258, 421, 88, 48}, false, false, false);
    addControl("yoiTime", {632, 418, 166, 52}, {694, 421, 102, 48}, false, false, false);
    addControl("yoiShift", {802, 418, 147, 52}, {866, 421, 83, 48}, false, false, false);
    // VOICE page
    addControl("vowelMorph", {300, 248, 300, 50}, {180, 280, 110, 26}, false, false, false);
    addControl("character", {682, 310, 76, 76}, {670, 414, 100, 26}, true, false, false);
    addControl("talk", {832, 310, 76, 76}, {820, 414, 100, 26}, true, false, false);
    control("vowelMorph")->label->setJustificationType(juce::Justification::centredLeft);
    // SMASH: its amount in the strip (every page), its detail on the DRIVE page.
    addControl("smash", juce::Rectangle<float>(2.0f * stripSmashRadius + 12.0f, 2.0f * stripSmashRadius + 12.0f).withCentre(stripSmashCentre),
               stripSmashValueBounds, true, false, false);
    control("smash")->label->setJustificationType(juce::Justification::centredLeft);
    addControl("smashTime", juce::Rectangle<float>(76, 76).withCentre(smashTimeCentre),
               {smashTimeCentre.x - 62.0f, 469, 124, 26}, true, false, false);
    addControl("smashBalance", juce::Rectangle<float>(76, 76).withCentre(smashBalanceCentre),
               {smashBalanceCentre.x - 62.0f, 469, 124, 26}, true, false, false);

    addSwitch("subSafe", {181, 1045, 103, 55});
    addSwitch("motionEnable", motionSwitchBounds);
    addSwitch("bypass", bypassBounds);
    addSwitch("motionSync", lfoCells[3]);
    addSwitch("vowel", vowelSwitchBounds);

    auto addAction = [this](std::unique_ptr<juce::Button>& button, const char* name,
                           const juce::String& tooltip, std::function<void()> action) {
        button = std::make_unique<InvisibleAction>();
        button->setName(name);
        button->setButtonText(name);
        button->setTooltip(tooltip);
        button->setMouseCursor(juce::MouseCursor::PointingHandCursor);
        button->setWantsKeyboardFocus(false);
        button->onClick = [this, action = std::move(action)] { idlePolicy.userInput(vfd::ui::monotonicMs()); action(); };
        addAndMakeVisible(*button);
    };
    addAction(randomButton, "Randomize", vfd::ui::words::generate,
              [this] {
                  if (savingPreset) return;
                  auto ids = ShiftyProcessor::randomizableParameterIds(); ids.add(ShiftyProcessor::engineLockId);
                  const bool all = std::all_of(ids.begin(), ids.end(), [this](const auto& id) { return plugin.isParameterLocked(id); });
                  if (all) { toast = vfd::ui::allLockedMessage; toastUntil = vfd::ui::monotonicMs() + 2500; }
                  else { plugin.randomizeParameters(); toast.clear(); }
                  idlePolicy.userInput(vfd::ui::monotonicMs()); updateValueLabels(); updatePage(); repaint(); });
    addAction(locksButton, "Locks", "Choose which parameters keep their values through RANDOM and preset changes. Locks do not stop your own changes.",
              [this] { showLocksMenu(); });
    addAction(undoButton, "Undo", "Undo the last change, preset, engine change or random variation", [this] {
        if(savingPreset)return; plugin.undo(); updateValueLabels(); updatePage(); repaint();
    });
    addAction(redoButton, "Redo", "Redo the last undone change", [this] {
        if(savingPreset)return; plugin.redo(); updateValueLabels(); updatePage(); repaint();
    });
    addAction(latestButton, "Use latest sound",
              "Switch this sound from the original 0.4 engine to the current CLASSIC engine. Undo returns to the original.",
              [this] { plugin.useLatestSound(); updatePage(); repaint(); });
    addAction(randomPresetButton, "Random preset",
              vfd::ui::words::shuffle,
              [this] { loadRandomPreset(); });
    // The star beside the preset name on every page. Only a saved or factory preset can be a favourite.
    addAction(favoriteButton, "Favorite", "", [this] {
        if (!loadedIsSaved) return;
        toggleFavorite(plugin.currentPresetFolder(), plugin.currentPresetName());
        updateFavoriteButton();
        repaint();
    });

    addAction(presetNameButton, "Preset menu", "Choose a saved preset", [this] { showPresetMenu(); });
    addAction(presetDropdownButton, "Preset dropdown", "Choose a saved preset", [this] { showPresetMenu(); });
    addAction(previousPresetButton, "Previous preset", "Previous saved preset", [this] { stepPreset(-1); });
    addAction(nextPresetButton, "Next preset", "Next saved preset", [this] { stepPreset(1); });
    addAction(savePresetButton, "Save preset", "Save this sound as a USER preset", [this] { beginPresetSave(); });
    addAction(cancelSaveButton, "Cancel save", "Cancel naming", [this] { savingPreset = false; saveFlow.cancel(); updatePage(); repaint(); });
    for (auto* b : { presetNameButton.get(), presetDropdownButton.get(), locksButton.get() }) {
        vfd::ui::openMenuOnPress(*b);
        auto action = b->onClick;
        b->onClick = [keepLook = menuLook, safe = juce::Component::SafePointer<ShiftyEditor>(this), action] {
            juce::MessageManager::callAsync([safe, action] { if (safe) action(); });
        };
    }
    addPaintedKeys();

    for (auto& c : controls) {
        c.slider->onValueChange = [this] { idlePolicy.userInput(vfd::ui::monotonicMs());
            live.morph=valueOf("vowelMorph");live.shift=valueOf("shift");updateValueLabels();repaint(); };
        c.label->onTextChange = [this, id = c.id, slider = c.slider.get(), label = c.label.get()] {
            const auto value = parseTypedValue(id, label->getText());
            if (value.has_value()) {
                // A typed value is one complete edit, so it becomes one Undo step.
                auto* parameter = plugin.parameters().getParameter(id);
                if (parameter != nullptr) parameter->beginChangeGesture();
                slider->setValue(*value, juce::sendNotificationSync);
                if (parameter != nullptr) parameter->endChangeGesture();
            }
            // Text that is not a value of this control changes nothing; the box shows the value again.
            updateValueLabels();
        };
    }
    for (auto& s : switches)
        s.button->onClick = [this] { updatePage(); repaint(); };

    addAndMakeVisible(presetSearch);
    presetSearch.setName("Search presets");
    presetSearch.setMultiLine(false);
    presetSearch.setFont(juce::Font(juce::FontOptions(normalTypeface).withHeight(22.0f)));
    presetSearch.setTextToShowWhenEmpty("Search presets", muted);
    presetSearch.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff073828));
    presetSearch.setColour(juce::TextEditor::textColourId, screenText);
    presetSearch.setColour(juce::TextEditor::outlineColourId, screenLine);
    presetSearch.setColour(juce::TextEditor::focusedOutlineColourId, lime);
    presetSearch.onTextChange = [this] { refreshPresetList(); updatePage(); repaint(); };
    // Return and Escape end the search and give the keyboard back: the arrows then browse the whole bank.
    // Return no longer loads a row; double-click one, or use the arrows.
    presetSearch.onReturnKey = [this] { if (isShowing()) grabKeyboardFocus(); };
    presetSearch.onEscapeKey = [this] { if (isShowing()) grabKeyboardFocus(); };

    for (auto* editor : { &presetNameEditor, &presetFolderEditor }) {
        addAndMakeVisible(*editor);
        editor->setMultiLine(false);
        editor->setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff073828));
        editor->setColour(juce::TextEditor::textColourId, screenText);
        editor->setColour(juce::TextEditor::outlineColourId, lime);
        editor->setColour(juce::TextEditor::focusedOutlineColourId, lime);
        editor->onReturnKey = [this] { finishPresetSave(); };
        editor->onEscapeKey = [this] { savingPreset = false; updatePage(); repaint(); };
        editor->onTextChange = [this] { repaint(); };
    }
    presetNameEditor.setName("Preset name");
    presetFolderEditor.setName("Preset folder");
    presetNameEditor.setTextToShowWhenEmpty("Preset name", muted);
    presetFolderEditor.setTextToShowWhenEmpty("Folder (optional)", muted);

    juce::PropertiesFile::Options favoriteOptions;
    favoriteOptions.applicationName = "SHIFTY";
    favoriteOptions.filenameSuffix = "settings";
    favoriteOptions.folderName = "YOI-BOI/SHIFTY";
    favoriteOptions.osxLibrarySubFolder = "Application Support";
    favoriteOptions.storageFormat = juce::PropertiesFile::storeAsXML;
    favoritesFile = std::make_unique<juce::PropertiesFile>(favoriteOptions);
    favorites.addLines(favoritesFile->getValue("favorites"));
    favorites.removeEmptyStrings();

    infoButton = std::make_unique<vfd::InfoButton>(vfd::themeFor("SHIFTY"), normalTypeface);
    infoButton->paintKey = [theme = vfd::themeFor("SHIFTY"), face = normalTypeface]
        (juce::Graphics& g, juce::Rectangle<float> bounds, bool over, bool down) {
        // BEFORE's molded key; restore the graphics state before the shared button paints its update light.
        juce::Graphics::ScopedSaveState state(g);
        const auto scale = juce::jmin(bounds.getWidth() / 96.0f, bounds.getHeight() / 38.0f);
        g.addTransform(juce::AffineTransform::scale(scale).translated(
            bounds.getX() + (bounds.getWidth() - 96.0f * scale) * 0.5f,
            bounds.getY() + (bounds.getHeight() - 38.0f * scale) * 0.5f));
        const juce::Rectangle<float> socket(1, 1, 94, 36);
        g.setColour(juce::Colours::black.withAlpha(0.44f));
        g.fillRoundedRectangle(socket.translated(0, 1), 11);
        g.setGradientFill(juce::ColourGradient(theme.socket.darker(0.5f), 0, 1,
                                              theme.socket.brighter(0.32f), 0, 37, false));
        g.fillRoundedRectangle(socket, 10);
        g.setColour(theme.accent.withAlpha(0.25f));
        g.drawRoundedRectangle(socket.reduced(0.5f), 10, 0.8f);
        g.setColour(juce::Colours::black.withAlpha(0.73f));
        g.fillRoundedRectangle({ 5, 4, 86, 29 }, 8);
        const auto cap = juce::Rectangle<float>(7, down ? 7.0f : 5.0f, 82, 26);
        if (!down) {
            g.setColour(theme.keyBottom.darker(0.7f));
            g.fillRoundedRectangle(cap.translated(0, 3), 7);
        }
        const auto top = over ? theme.keyTop.brighter(0.12f) : theme.keyTop;
        g.setGradientFill(juce::ColourGradient(top, 0, cap.getY(), theme.keyBottom,
                                              0, cap.getBottom(), false));
        g.fillRoundedRectangle(cap, 7);
        g.setColour(juce::Colours::white.withAlpha(down ? 0.30f : 0.75f));
        g.drawRoundedRectangle(cap.reduced(0.65f), 6.2f, 0.8f);
        g.setColour(theme.accent.withAlpha(0.24f));
        g.drawHorizontalLine(static_cast<int>(cap.getBottom() - 2), 15, 81);
        g.setFont(vfd::font(face, 12.5f).withExtraKerningFactor(0.16f));
        g.setColour(theme.keyInk);
        g.drawText("INFO", cap.translated(0, -0.3f), juce::Justification::centred, false);
    };
    infoOverlay = std::make_unique<vfd::InfoOverlay>("SHIFTY", vfd::themeFor("SHIFTY"),
        BinaryData::VfdLogo_svg, static_cast<size_t>(BinaryData::VfdLogo_svgSize), normalTypeface);
    infoButton->onClick = [this] { infoOverlay->open(infoButton.get()); };
    addAndMakeVisible(*infoButton);
    addChildComponent(*infoOverlay);

    refreshPresetList();
    syncLoadedPreset();
    updateValueLabels();
    updatePage();
    setResizable(true, false);
    const auto smallest = sizeFor(0.75), largest = sizeFor(sizeChoices.back());
    setResizeLimits(smallest.x, smallest.y, largest.x, largest.y);
    getConstrainer()->setFixedAspectRatio(static_cast<double>(shellWidth) / editorHeight);
    // Open at the size saved with the project, or the largest standard size that fits the display.
    juce::Rectangle<int> userArea;
    if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        userArea = display->userBounds.toNearestInt();
    double scale = juce::jlimit(0.75, sizeChoices.back(), plugin.editorScale());
    if (!userArea.isEmpty() && !vfd::ui::sizeFits(sizeFor(1.0),static_cast<float>(scale),userArea)) {
        const auto fitting = sizesFitting(userArea);
        if(!fitting.empty())scale=fitting.back();
    }
    const auto size = sizeFor(scale);
    setSize(size.x, size.y);
    sizeReady = true;
    startTimer(33);
    hostKeys.apply();
}

ShiftyEditor::~ShiftyEditor() { stopTimer(); tooltips.reset(); setLookAndFeel(nullptr); }

void ShiftyEditor::addControl(const char* id, juce::Rectangle<float> hit,
                              juce::Rectangle<float> value, bool rotary, bool darkText, bool lockable) {
    controls.emplace_back();
    auto& c = controls.back();
    c.id = id;
    c.hit = hit;
    c.value = value;
    c.darkText = darkText;
    c.slider = std::make_unique<InvisibleSlider>();
    if (c.id == "vowelMorph") {
        // The drawn track's OO..EE marks span x 324..576 of the 300..600 hit area (see drawVowelBar).
        c.slider->setDrag(InvisibleSlider::Drag::track, 250, {24.0 / 300.0, 276.0 / 300.0});
    } else if (rotary) {
        c.slider->setDrag(InvisibleSlider::Drag::knob, 250);
    } else {
        // Bipolar strips get more travel so 1% is still about two pixels.
        const bool bipolar = c.id == "envAmount" || c.id == "yoiShift";
        c.slider->setDrag(InvisibleSlider::Drag::strip, bipolar ? 400 : 250);
    }
    c.slider->setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    vfd::ui::configureSlider(*c.slider);
    c.slider->setPopupMenuEnabled(false);
    juce::String description = displayNameFor(c.id);
    if (c.id == "shift") description = "Shift: move the formants lower (bigger, darker) or higher (smaller, brighter) while keeping the notes";
    else if (c.id == "focus") description = "Focus: TALK formant width, MOUTH grain length, CLASSIC envelope detail";
    else if (c.id == "bite") description = "Bite: TALK resonance and drive into the vowels, MOUTH pitch-synchronous buzz, CLASSIC contrast";
    else if (c.id == "drive") description = "Drive: analog-modelled saturation before the formant engine. Choose SOFT, TAPE, TUBE or FUZZ on the DRIVE page (or right-click here); the level stays about the same as you turn it up";
    else if (c.id == "smash") description = "Smash: the finisher at the end of the chain. Three-band upward and downward compression, like the classic OTT setting: loud parts come down, quiet parts, tails and fizz come up. The level stays close to the input, and with SUB SAFE on the sub is left alone. TIME and UP/DOWN are on the DRIVE page";
    else if (c.id == "smashTime") description = "Smash time: how fast SMASH grabs and lets go, from 0.25x (fast, punchy) to 4x (slow, smooth)";
    else if (c.id == "smashBalance") description = "Smash up/down: turn left for only the downward part (loud parts down), right for only the upward part (quiet parts up), middle for both";
    else if (c.id == "mix") description = "Mix: blend in the formant effect; 100% gives the clearest change";
    else if (c.id == "output") description = "Output: SHIFTY's final level, from -24 to +6 dB";
    else if (c.id == "vowelMorph") description = "Vowel: morph OO, OH, AH, EH, EE (TALK) or the mouth shape (MOUTH)";
    else if (c.id == "character") description = "Character macro: more resonance, bite and drive (MOUTH: adds the vowel's mouth shape)";
    else if (c.id == "talk") description = "Talk macro: more envelope, YOI and Motion movement";
    else if (c.id == "envAmount") description = "Envelope amount: louder notes open the vowel (TALK) or raise SHIFT (MOUTH, CLASSIC); negative reverses";
    else if (c.id == "envAttack") description = "Envelope attack";
    else if (c.id == "envRelease") description = "Envelope release";
    else if (c.id == "yoiAmount") description = "YOI amount: each new note sweeps the vowel from FROM to TO";
    else if (c.id == "yoiTime") description = "YOI sweep time";
    else if (c.id == "yoiShift") description = "YOI shift: formant offset at the start of each sweep, gliding back to zero";
    const juce::String how = c.id == "vowelMorph" ? "Click or drag along the bar" :
                             rotary ? "Drag up or down" : "Drag up or right to raise";
    c.slider->setTooltip(description + ". " + how + ", hold Shift for fine steps, double click to reset, right click to lock it through RANDOM and preset changes.");
    c.slider->onContextMenu = [this, parameterId = c.id, slider = c.slider.get()] {
        showParameterLockMenu(parameterId, slider);
    };
    if (rotary) c.slider->setRotaryParameters(startAngle, endAngle, true);
    if (auto* parameter = plugin.parameters().getParameter(id)) {
        c.slider->setName(parameter->getName(80));
        c.slider->setDoubleClickReturnValue(true,
            parameter->convertFrom0to1(parameter->getDefaultValue()));
    }
    addAndMakeVisible(*c.slider);
    c.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        plugin.parameters(), id, *c.slider);

    c.label = std::make_unique<ValueLabel>(*c.slider, !rotary);
    c.label->setJustificationType(juce::Justification::centred);
    c.label->setMinimumHorizontalScale(1.0f);
    c.label->setBorderSize(juce::BorderSize<int>(0));
    c.label->setColour(juce::Label::textColourId, darkText ? ink : screenText);
    c.label->setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    c.label->setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
    c.label->setColour(juce::Label::textWhenEditingColourId, darkText ? ink : screenText);
    c.label->setEditable(false, true, false);
    c.label->setName(displayNameFor(c.id) + " value");
    c.label->setTooltip(displayNameFor(c.id) + ": double click to type a value" + typingHint(c.id));
    addAndMakeVisible(*c.label);
    if (rotary && lockable) {
        c.lockButton = std::make_unique<InvisibleAction>();
        c.lockButton->setName(c.id + " randomization lock");
        c.lockButton->setMouseCursor(juce::MouseCursor::PointingHandCursor);
        c.lockButton->onClick = [this, parameterId = c.id] {
            plugin.setParameterLocked(parameterId, !plugin.isParameterLocked(parameterId));
            repaint();
        };
        addAndMakeVisible(*c.lockButton);
    }
}

void ShiftyEditor::addSwitch(const char* id, juce::Rectangle<float> hit) {
    switches.emplace_back();
    auto& s = switches.back();
    s.id = id;
    s.hit = hit;
    s.button = std::make_unique<InvisibleToggle>();
    s.button->setWantsKeyboardFocus(false);
    s.button->onStateChange = [this] { repaint(); };
    if (auto* parameter = plugin.parameters().getParameter(id))
        s.button->setName(parameter->getName(80));
    s.button->onContextMenu = [this, parameterId = s.id, button = s.button.get()] {
        showParameterLockMenu(parameterId, button);
    };
    s.button->setTooltip(s.id == "motionEnable" ? "Turn motion on or off" :
                         s.id == "bypass" ? "Bypass SHIFTY" :
                         s.id == "motionSync" ? "Sync movement to the host tempo (it keeps running at the host tempo while the transport is stopped)" :
                         s.id == "vowel" ? "CLASSIC: add the optional vowel color contour. Right click to lock it through RANDOM and preset changes." :
                         "Protect the original low end");
    addAndMakeVisible(*s.button);
    s.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        plugin.parameters(), id, *s.button);
}

ShiftyEditor::Control* ShiftyEditor::control(const char* id) noexcept {
    for (auto& c : controls) if (c.id == id) return &c;
    return nullptr;
}

ShiftyEditor::Switch* ShiftyEditor::controlSwitch(const char* id) noexcept {
    for (auto& s : switches) if (s.id == id) return &s;
    return nullptr;
}

float ShiftyEditor::valueOf(const char* id) const noexcept {
    if (auto* value = plugin.parameters().getRawParameterValue(id)) return value->load();
    return 0.0f;
}

bool ShiftyEditor::isOn(const char* id) const noexcept { return valueOf(id) > 0.5f; }

void ShiftyEditor::setParameter(const char* id, float value) {
    if (auto* parameter = plugin.parameters().getParameter(id)) {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
        parameter->endChangeGesture();
    }
}

void ShiftyEditor::updateValueLabels() {
    for (auto& c : controls)
        if (!c.label->isBeingEdited()) {
            c.label->setText(formatValue(c.id, static_cast<float>(c.slider->getValue())),
                             juce::dontSendNotification);
            if (c.lockButton) {
                const bool locked = plugin.isParameterLocked(c.id);
                c.lockButton->setTooltip((locked ? "Unlock " : "Lock ") + c.slider->getName()
                    + (locked ? "" : " to keep its value through RANDOM and preset changes"));
                c.lockButton->setToggleState(locked, juce::dontSendNotification);
            }
        }
}

void ShiftyEditor::showPageForTesting(Page newPage, MotionTab tab) {
    page = newPage;
    motionTab = tab;
    live = plugin.display();
    updatePage();
    repaint();
}

void ShiftyEditor::selectPresetFilterForTesting(int filter, const juce::String& folder) {
    presetFilter = static_cast<PresetFilter>(juce::jlimit(0, 2, filter));
    presetFolderFilter = folder;
    refreshPresetList();
    updatePage();repaint();
}

int ShiftyEditor::presetCountForTesting() const noexcept { return static_cast<int>(presetItems.size()); }

juce::Slider* ShiftyEditor::sliderForTesting(const juce::String& id) noexcept {
    for (auto& c : controls) if (c.id == id) return c.slider.get();
    return nullptr;
}

void ShiftyEditor::updatePage() {
    idlePolicy.userInput(vfd::ui::monotonicMs());
    const auto engine = plugin.engineMode();
    const bool original = engine == EngineMode::original;
    const bool onMotion = page == Page::motion;
    const bool onVoice = page == Page::voice;
    const bool onPresets = page == Page::presets;
    // The vowel bar sits higher on TALK than on MOUTH (where pitch comes first).
    if (auto* vowel = control("vowelMorph")) {
        vowel->hit = engine == EngineMode::mouth ? juce::Rectangle<float>{300, 318, 300, 50}
                                                  : juce::Rectangle<float>{300, 248, 300, 50};
        vowel->value = engine == EngineMode::mouth ? juce::Rectangle<float>{180, 346, 110, 26}
                                                    : juce::Rectangle<float>{180, 280, 110, 26};
    }
    for (auto& c : controls) {
        bool visible = true;
        if (c.id == "motionDepth") visible = onMotion && motionTab == MotionTab::lfo;
        else if (c.id == "motionFreeHz") visible = onMotion && motionTab == MotionTab::lfo && !isOn("motionSync");
        else if (c.id.startsWith("env")) visible = onMotion && motionTab == MotionTab::envelope && !original;
        else if (c.id.startsWith("yoi")) visible = onMotion && motionTab == MotionTab::yoi && !original;
        else if (c.id == "vowelMorph") visible = onVoice && (engine == EngineMode::talk || engine == EngineMode::mouth);
        else if (c.id == "character" || c.id == "talk") visible = onVoice && !original;
        else if (c.id == "smashTime" || c.id == "smashBalance") visible = page == Page::drive;
        c.slider->setVisible(visible);
        c.label->setVisible(visible);
    }
    if (auto* sync = controlSwitch("motionSync")) sync->button->setVisible(onMotion && motionTab == MotionTab::lfo);
    if (auto* vowel = controlSwitch("vowel")) {
        vowel->hit = original ? originalVowelBounds : vowelSwitchBounds;
        vowel->button->setVisible(onVoice && (engine == EngineMode::classic || original));
    }
    latestButton->setVisible(onVoice && original);
    favoriteButton->setVisible(!savingPreset);
    for (auto* b : { presetNameButton.get(), presetDropdownButton.get(), randomPresetButton.get(),
                     previousPresetButton.get(), nextPresetButton.get() }) b->setVisible(!savingPreset);
    savePresetButton->setVisible(true);
    cancelSaveButton->setVisible(savingPreset);
    for (auto& key : paintedKeys) key.button->setVisible(!savingPreset && key.visible());
    randomButton->setEnabled(!savingPreset);
    for (auto& c : controls) { c.slider->setEnabled(!savingPreset); c.label->setEnabled(!savingPreset); }
    for (auto& sw : switches) sw.button->setEnabled(!savingPreset);
    updateFavoriteButton();
    presetSearch.setVisible(onPresets && !savingPreset);

    presetNameEditor.setVisible(onPresets && savingPreset);
    presetFolderEditor.setVisible(onPresets && savingPreset);
    resized();
}

juce::Rectangle<int> ShiftyEditor::scaled(juce::Rectangle<float> r) const {
    const float sx = static_cast<float>(getWidth()) / shellWidth;
    const float sy = static_cast<float>(getHeight()) / editorHeight;
    const int left=juce::roundToInt((r.getX()-shellX)*sx), top=juce::roundToInt((r.getY()-shellY)*sy);
    return {left,top,juce::roundToInt((r.getRight()-shellX)*sx)-left,
                     juce::roundToInt((r.getBottom()-shellY)*sy)-top};
}

juce::Point<float> ShiftyEditor::designPoint(juce::Point<float> p) const {
    return { p.x * shellWidth / static_cast<float>(getWidth()) + shellX,
             p.y * editorHeight / static_cast<float>(getHeight()) + shellY };
}

void ShiftyEditor::paintShell(juce::Graphics& g) {
    // Scale the shell (and its glow mask) once per size and screen density, then blit it 1:1.
    // A logical-size cache was upsampled, and soft, on Retina.
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const int width = juce::jmax(1, juce::roundToInt(getWidth() * scale));
    const int height = juce::jmax(1, juce::roundToInt(getHeight() * scale));
    if (shell.isValid() && (scaledShell.getWidth() != width || scaledShell.getHeight() != height)) {
        scaledShell = juce::Image(juce::Image::RGB, width, height, false);
        juce::Graphics shellGraphics(scaledShell);
        shellGraphics.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        shellGraphics.drawImage(shell, 0, 0, width, height, shellX, shellY, shellWidth, editorHeight);
        if (glowMask.isValid()) {
            scaledGlow = juce::Image(juce::Image::ARGB, width, height, true);
            juce::Graphics glowGraphics(scaledGlow);
            glowGraphics.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
            glowGraphics.drawImage(glowMask, 0, 0, width, height, shellX, shellY, shellWidth, editorHeight);
        }
    }
    if (scaledShell.isValid()) g.drawImage(scaledShell, getLocalBounds().toFloat());
}

void ShiftyEditor::paintGlow(juce::Graphics& g) {
    // The translucent shell lights up from inside with what SHIFTY is doing: brightness follows the
    // output, the light rides up the shell as the formants move up (SHIFT, plus any Motion, ENV or
    // YOI movement) and down as they move down, and its tint follows the vowel from OO to EE.
    if (glowLevel < 0.004f || !scaledGlow.isValid()) return;
    const auto bounds = getLocalBounds().toFloat();
    const float height = bounds.getHeight();
    const float position = 0.5f - 0.42f * juce::jlimit(-1.0f, 1.0f, glowShift / 12.0f);
    const juce::Point<float> centre { bounds.getCentreX(), bounds.getY() + height * position };
    const auto engine = plugin.engineMode();
    const float vowel = engine == EngineMode::talk || engine == EngineMode::mouth
                            ? juce::jlimit(0.0f, 1.0f, glowVowel / 4.0f) : 0.35f;
    const auto tint = juce::Colour(0xffbfffc8).interpolatedWith(juce::Colour(0xffe2ff9e), vowel);
    juce::ColourGradient light(tint.withAlpha(0.56f * glowLevel), centre,
                               tint.withAlpha(0.08f * glowLevel), centre.translated(0.0f, height * 0.62f), true);
    light.addColour(0.45, tint.withAlpha(0.3f * glowLevel));
    g.setGradientFill(light);
    g.drawImageTransformed(scaledGlow, juce::AffineTransform::scale(bounds.getWidth() / scaledGlow.getWidth(),
                                                                    height / scaledGlow.getHeight()), true);
}

void ShiftyEditor::resized() {
    const float scale = static_cast<float>(getWidth()) / shellWidth;
    for (auto& c : controls) {
        c.slider->setBounds(scaled(c.hit));
        c.label->setBounds(scaled(c.value));
        float fontSize = c.id == "shift" ? 46.0f : c.id == "output" ? 25.0f : 31.0f;
        if (c.id.startsWith("motion") || c.id.startsWith("env") || c.id.startsWith("yoi")) fontSize = 22.0f;
        if (c.id == "vowelMorph" || c.id == "character" || c.id == "talk" || c.id == "smashTime" || c.id == "smashBalance") fontSize = 20.0f;
        if (c.id == "smash") fontSize = 23.0f;
        c.label->setFont(juce::Font(juce::FontOptions(normalTypeface).withHeight(fontSize * scale)));
        if (c.lockButton) c.lockButton->setBounds(scaled(knobLockBounds(c.id)));
    }
    for (auto& s : switches) s.button->setBounds(scaled(s.hit.withSizeKeepingCentre(juce::jmax(42.0f,s.hit.getWidth()),juce::jmax(42.0f,s.hit.getHeight()))));
    randomButton->setBounds(scaled(randomBounds));
    locksButton->setBounds(scaled(locksBounds));
    undoButton->setBounds(scaled(undoBounds.withHeight(42)));
    redoButton->setBounds(scaled(redoBounds.withHeight(42)));
    latestButton->setBounds(scaled(latestButtonBounds));
    const auto row = presetRowBounds();
    presetNameButton->setBounds(row.name); presetDropdownButton->setBounds(row.dropdown);
    randomPresetButton->setBounds(row.shuffle); previousPresetButton->setBounds(row.previous);
    nextPresetButton->setBounds(row.next); savePresetButton->setBounds(row.save);
    cancelSaveButton->setBounds(scaled({752, 451, 150, 42}));
    for (auto& key : paintedKeys) {
        // Library row targets follow the re-spaced rows without overlapping their neighbours.
        const float minHeight = key.button->getName().startsWith("Row favourite ") ? presetRowHeight : 42.0f;
        key.button->setBounds(scaled(key.art.withSizeKeepingCentre(
            juce::jmax(42.0f, key.art.getWidth()), juce::jmax(minHeight, key.art.getHeight()))));
    }
    favoriteButton->setBounds(favoriteBounds());
    presetSearch.setBounds(scaled(presetSearchBounds));
    presetSearch.setFont(juce::Font(juce::FontOptions(normalTypeface).withHeight(22.0f * scale)));
    presetNameEditor.setBounds(scaled({300, 305, 540, 44}));
    presetNameEditor.setFont(juce::Font(juce::FontOptions(normalTypeface).withHeight(26.0f * scale)));
    presetFolderEditor.setBounds(scaled({300, 357, 420, 40}));
    presetFolderEditor.setFont(juce::Font(juce::FontOptions(normalTypeface).withHeight(22.0f * scale)));
    if (infoButton) infoButton->setBounds(scaled({486, 1265, 152, 60}));
    if (infoOverlay) infoOverlay->setEditorBounds(getLocalBounds(), sizeFor(1.0));
    const bool geometryChanged=previousEditorSize!=juce::Point<int>(getWidth(),getHeight());
    previousEditorSize={getWidth(),getHeight()};
    if (sizeReady && geometryChanged) plugin.setEditorScale(static_cast<double>(getWidth()) / baseWidth);
}

void ShiftyEditor::drawText(juce::Graphics& g, const juce::String& str,
                            juce::Rectangle<float> bounds, float size, juce::Colour colour,
                            juce::Justification alignment) const {
    // These coordinates are shell-art units; 15.51 units is 10 px in the 650 px editor.
    // Preserve the requested ink, especially dark text painted on the lime segment caps.
    g.setFont(juce::Font(juce::FontOptions(normalTypeface).withHeight(
        juce::jmax(size, 10.0f * shellWidth / baseWidth))));
    g.setColour(colour);
    g.drawText(str, bounds, alignment, true);
}

void ShiftyEditor::drawSegments(juce::Graphics& g, juce::Rectangle<float> area, const juce::StringArray& labels,
                                int selected, float textSize) const {
    g.setColour(juce::Colour(0xff123f31));
    g.fillRoundedRectangle(area, area.getHeight() * 0.5f);
    g.setColour(screenLine);
    g.drawRoundedRectangle(area, area.getHeight() * 0.5f, 1.4f);
    const float width = area.getWidth() / static_cast<float>(labels.size());
    for (int i = 0; i < labels.size(); ++i) {
        const auto cell = juce::Rectangle<float>(area.getX() + width * static_cast<float>(i), area.getY(), width, area.getHeight());
        if (i == selected) {
            g.setColour(lime.withAlpha(0.88f));
            g.fillRoundedRectangle(cell.reduced(3.0f), (area.getHeight() - 6.0f) * 0.5f);
        }
        drawText(g, labels[i], cell, textSize, i == selected ? ink : screenText);
    }
}

void ShiftyEditor::drawVowelBar(juce::Graphics& g, juce::Rectangle<float> track, float value,
                                float liveValue, bool showLive) const {
    g.setColour(juce::Colour(0xff123f31));
    g.fillRoundedRectangle(track, track.getHeight() * 0.5f);
    g.setColour(screenLine);
    g.drawRoundedRectangle(track, track.getHeight() * 0.5f, 1.4f);
    const auto xAt = [&track](float v) { return track.getX() + 14.0f + (track.getWidth() - 28.0f) * juce::jlimit(0.0f, 4.0f, v) / 4.0f; };
    for (int v = 0; v <= 4; ++v) {
        const float x = xAt(static_cast<float>(v));
        g.setColour(muted.withAlpha(0.6f));
        g.drawVerticalLine(juce::roundToInt(x), track.getY() + 6.0f, track.getBottom() - 6.0f);
        drawText(g, vowelName(v), {x - 24.0f, track.getBottom() + 2.0f, 48.0f, 22.0f}, 17.0f,
                 juce::roundToInt(value) == v ? lime : muted);
    }
    g.setColour(lime.withAlpha(0.35f));
    g.fillRoundedRectangle(juce::Rectangle<float>(track.getX() + 3.0f, track.getY() + 3.0f,
                                                  xAt(value) - track.getX() - 3.0f, track.getHeight() - 6.0f),
                           (track.getHeight() - 6.0f) * 0.5f);
    if (showLive) {
        g.setColour(neon);
        g.fillEllipse(xAt(liveValue) - 5.0f, track.getCentreY() - 5.0f, 10.0f, 10.0f);
    }
    g.setColour(lime);
    g.fillEllipse(xAt(value) - 12.0f, track.getCentreY() - 12.0f, 24.0f, 24.0f);
    g.setColour(ink);
    g.drawEllipse(xAt(value) - 12.0f, track.getCentreY() - 12.0f, 24.0f, 24.0f, 2.0f);
}

void ShiftyEditor::drawCell(juce::Graphics& g, juce::Rectangle<float> area, const juce::String& label,
                            const juce::String& value, bool active) const {
    if (label.isNotEmpty())
        drawText(g, label, area.withTrimmedLeft(8.0f).withWidth(area.getWidth() * 0.45f), 19.0f,
                 active ? screenText : muted, juce::Justification::centredLeft);
    if (value.isNotEmpty())
        drawText(g, value, area.withTrimmedLeft(area.getWidth() * 0.42f).withTrimmedRight(6.0f), 21.0f,
                 active ? lime : muted, juce::Justification::centred);
}

void ShiftyEditor::drawEngineNote(juce::Graphics& g, const juce::String& text) const {
    g.setFont(juce::Font(juce::FontOptions(normalTypeface).withHeight(20.0f)));
    g.setColour(muted);
    g.drawMultiLineText(text,186,320,750,juce::Justification::centred,0);
}

void ShiftyEditor::paint(juce::Graphics& g) {
    paintShell(g);
    paintGlow(g);
    drawPresetRow(g);

    juce::Graphics::ScopedSaveState state(g);
    const float sx = static_cast<float>(getWidth()) / shellWidth;
    const float sy = static_cast<float>(getHeight()) / editorHeight;
    g.addTransform(juce::AffineTransform(sx, 0.0f, -shellX * sx,
                                          0.0f, sy, -shellY * sy));
    drawHeader(g);
    if (page == Page::sound) drawSoundScreen(g);
    else if (page == Page::voice) drawVoiceScreen(g);
    else if (page == Page::drive) drawDriveScreen(g);
    else if (page == Page::motion) drawMotionScreen(g);
    else drawPresetsScreen(g);
    drawControlPanel(g);
    drawUtilityPanel(g);
    for (const auto& key : paintedKeys)
        if (key.button->isVisible()) vfd::ui::paintHeld(g, key.art, key.button->isDown());
    for (const auto& c : controls)
        if (c.lockButton) vfd::ui::paintHeld(g, knobLockBounds(c.id), c.lockButton->isDown());
    for (const auto& sw : switches)
        if (sw.button->isVisible()) vfd::ui::paintHeld(g, sw.hit, sw.button->isDown());
}

void ShiftyEditor::drawHeader(juce::Graphics& g) {
    const char* labels[] = {"SOUND", "VOICE", "DRIVE", "MOTION", "PRESETS"};
    for (int i = 0; i < pageCount; ++i) {
        const bool selected = static_cast<int>(page) == i;
        if (selected) {
            g.setColour(lime.withAlpha(0.86f));
            g.fillRoundedRectangle(pageTabs[i].reduced(2), 9.0f);
        }
        drawText(g, labels[i], pageTabs[i], 15.0f, selected ? ink : screenText);
    }
    if (glowLevel > 0.004f) {
        // The power LED blooms with the same light as the shell.
        const juce::Point<float> led {943.0f, 137.0f};
        g.setGradientFill(juce::ColourGradient(lime.withAlpha(0.55f * glowLevel), led,
                                               lime.withAlpha(0.0f), led.translated(30.0f, 0.0f), true));
        g.fillEllipse(juce::Rectangle<float>(60.0f, 60.0f).withCentre(led));
    }
    g.setColour(lime.withAlpha(0.9f));
    g.fillEllipse(932.0f, 126.0f, 22.0f, 22.0f);
}

void ShiftyEditor::drawSoundScreen(juce::Graphics& g) {
    const auto engine = plugin.engineMode();
    if (engine == EngineMode::original) {
        // The ORIGINAL SOUND badge, with its upgrade key.
        const auto badge = engineSelectorBounds;
        g.setColour(juce::Colour(0xff215d32));
        g.fillRoundedRectangle(badge, 20.0f);
        g.setColour(lime);
        g.drawRoundedRectangle(badge, 20.0f, 1.6f);
        drawText(g, juce::String::fromUTF8("ORIGINAL · UPGRADE"), badge, 18.0f, lime);
    } else {
        drawSegments(g, engineSelectorBounds, {"TALK", "MOUTH", "CLASSIC"},
                     engine == EngineMode::talk ? 0 : engine == EngineMode::mouth ? 1 : 2, 19.0f);
    }
    if (plugin.isParameterLocked(ShiftyProcessor::engineLockId))
        drawPadlock(g, engineLockBounds, true, screenText, juce::Colour(0xff073828));

    // The all-page preset row puts the engine pill below BEFORE's header.
    // Retain the status row and restore the original 11-unit pill/plot gap.
    const juce::Rectangle<float> graph {230.0f, 300.0f, 700.0f, 141.0f};
    g.setColour(juce::Colour(0xff236944).withAlpha(0.48f));
    for (int i = 0; i <= 16; ++i) {
        const float x = graph.getX() + graph.getWidth() * i / 16.0f;
        g.drawVerticalLine(juce::roundToInt(x), graph.getY(), graph.getBottom());
    }
    for (int i = 0; i <= 4; ++i) {
        const float y = graph.getY() + graph.getHeight() * i / 4.0f;
        g.drawHorizontalLine(juce::roundToInt(y), graph.getX(), graph.getRight());
    }

    // The analyzer's x axis: point i sits at 20 Hz * (nyquist / 20 Hz)^(i / 63).
    const double rate = plugin.getSampleRate() > 0.0 ? plugin.getSampleRate() : 48000.0;
    const auto xForHz = [&graph, rate](float hz) {
        return graph.getX() + graph.getWidth() * std::log(juce::jmax(20.0f, hz) / 20.0f)
                              / std::log(static_cast<float>(rate * 0.5) / 20.0f);
    };
    const float cut = juce::jlimit(60.0f, 200.0f, valueOf("subCut"));
    const float cutX = xForHz(cut);
    if (isOn("subSafe")) {
        g.setColour(lime.withAlpha(0.07f));
        g.fillRect(juce::Rectangle<float>(graph.getX(), graph.getY(), cutX - graph.getX(), graph.getHeight()));
        g.setColour(lime.withAlpha(0.65f));
        g.drawVerticalLine(juce::roundToInt(cutX), graph.getY(), graph.getBottom());
    }
    const auto yForDb = [&graph](float db) {
        return graph.getBottom() - (juce::jlimit(-72.0f, 0.0f, db) + 72.0f) / 72.0f * graph.getHeight();
    };
    auto drawSpectrum = [&](const std::array<float, 64>& spectrum, juce::Colour colour, float thickness) {
        juce::Path path;
        for (size_t i = 0; i < spectrum.size(); ++i) {
            const float x = graph.getX() + graph.getWidth() * static_cast<float>(i) / 63.0f;
            const float magnitude = juce::jlimit(0.0f, 1.0f, spectrum[i]);
            const float y = yForDb(magnitude > 0.0f ? 20.0f * std::log10(magnitude) : -72.0f);
            if (i == 0) path.startNewSubPath(x, y);
            else path.lineTo(x, y);
        }
        g.setColour(colour);
        g.strokePath(path, juce::PathStrokeType(thickness, juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));
    };

    // Engine curves under the analyzer: TALK's resonance curve; CLASSIC's
    // detected (dotted) and relocated (solid) source envelope.
    juce::String status;
    if (engine == EngineMode::talk) {
        juce::Path fill, line;
        float peak = 1.0e-6f;
        std::array<float, displayPoints> response {};
        for (int i = 0; i < displayPoints; ++i) {
            response[static_cast<size_t>(i)] = TalkEngine::responseMagnitude(live.talk, displayFrequency(i, rate));
            peak = juce::jmax(peak, response[static_cast<size_t>(i)]);
        }
        fill.startNewSubPath(graph.getX(), graph.getBottom());
        for (int i = 0; i < displayPoints; ++i) {
            const float x = graph.getX() + graph.getWidth() * static_cast<float>(i) / 63.0f;
            const float y = yForDb(20.0f * std::log10(response[static_cast<size_t>(i)] / peak + 1.0e-6f) * 1.2f);
            fill.lineTo(x, y);
            if (i == 0) line.startNewSubPath(x, y);
            else line.lineTo(x, y);
        }
        fill.lineTo(graph.getRight(), graph.getBottom());
        fill.closeSubPath();
        g.setColour(lime.withAlpha(0.16f));
        g.fillPath(fill);
        g.setColour(lime.withAlpha(0.75f));
        g.strokePath(line, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        for (size_t k = 0; k < 2; ++k) {
            const float x = xForHz(live.talk.frequency[k]);
            g.setColour(lime.withAlpha(0.6f));
            g.drawVerticalLine(juce::roundToInt(x), graph.getY() + 4.0f, graph.getBottom());
            drawText(g, "F" + juce::String(static_cast<int>(k) + 1), {x - 18.0f, graph.getY() + 2.0f, 36.0f, 18.0f}, 14.0f, lime);
        }
        status = "TALK  " + vowelLabel(live.morph) + "  " + juce::String(live.shift, 1) + " ST";
    } else if (engine == EngineMode::mouth) {
        status = live.pitch > 0.0f
            ? juce::String(textPitch, 1) + " HZ  CONFIDENCE " + juce::String(juce::roundToInt(textConfidence * 100.0f)) + "%"
            : "MOUTH  NO PITCH  " + juce::String(live.shift, 1) + " ST";
    } else {
        if (live.envelopeValid) {
            juce::Path detected, moved;
            for (int i = 0; i < displayPoints; ++i) {
                const float x = graph.getX() + graph.getWidth() * static_cast<float>(i) / 63.0f;
                const float yd = yForDb(live.detected[static_cast<size_t>(i)] - 6.0f);
                const float ym = yForDb(live.moved[static_cast<size_t>(i)] - 6.0f);
                if (i == 0) { detected.startNewSubPath(x, yd); moved.startNewSubPath(x, ym); }
                else { detected.lineTo(x, yd); moved.lineTo(x, ym); }
            }
            juce::Path dashed;
            const float dashes[] = {6.0f, 6.0f};
            juce::PathStrokeType(2.0f).createDashedStroke(dashed, detected, dashes, 2);
            g.setColour(muted.withAlpha(0.9f));
            g.fillPath(dashed);
            g.setColour(lime);
            g.strokePath(moved, juce::PathStrokeType(2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        status = juce::String(engine == EngineMode::original ? "ORIGINAL 0.4" : "CLASSIC") + "  ENVELOPE  "
               + juce::String(live.shift, 1) + " ST";
    }
    if (engine != EngineMode::original && engine != EngineMode::mouth)
        status << "  " << driveModelNames[juce::jlimit(0, shifty::driveModelCount - 1, juce::roundToInt(valueOf("driveModel")))];
    drawSpectrum(inputSpectrum, muted, 2.0f);
    drawSpectrum(outputSpectrum, neon, 2.6f);
    g.setColour(screenText.withAlpha(0.85f));
    g.drawLine(graph.getX(), graph.getBottom(), graph.getRight(), graph.getBottom(), 1.8f);
    drawText(g, status, {230, 250, 360, 30}, 16.0f,
             screenText.withAlpha(0.9f), juce::Justification::centredRight);
    // Use the curve's dB mapping for equal 24 dB steps, with BEFORE's 22-point
    // face and three-unit optical centre offset. The unit clears the last tick.
    for (int i = 0; i < 4; ++i) {
        const float db = -24.0f * i;
        drawText(g, juce::String(-24 * i),
                 {i == 0 ? 175.0f : 166.0f, yForDb(db) - 11.0f, i == 0 ? 43.0f : 57.0f, 28.0f},
                 22.0f, screenText);
    }
    drawText(g, "dB", {170, 458, 53, 27}, 21.0f, screenText);
    drawText(g, "100", {xForHz(100.0f) - 38.0f, 449, 77, 30}, 21.0f, screenText);
    drawText(g, "1k", {xForHz(1000.0f) - 38.0f, 449, 77, 30}, 21.0f, screenText);
    drawText(g, "10k", {xForHz(10000.0f) - 38.0f, 449, 77, 30}, 21.0f, screenText);
}

void ShiftyEditor::drawScreenKnob(juce::Graphics& g, const char* id, const char* label,
                                  juce::Point<float> centre, float radius) {
    const auto* c = control(id);
    if (!c) return;
    const float lo = static_cast<float>(c->slider->getMinimum());
    const float hi = static_cast<float>(c->slider->getMaximum());
    const float fraction = hi > lo ? juce::jlimit(0.0f, 1.0f, (static_cast<float>(c->slider->getValue()) - lo) / (hi - lo)) : 0.0f;
    juce::Path track, arc;
    track.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
    g.setColour(juce::Colour(0xff1d5a3c));
    g.strokePath(track, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float angle = startAngle + fraction * (endAngle - startAngle);
    // A two-sided control (UP / DOWN) lights from its centre.
    const bool bipolar = lo < 0.0f && hi > 0.0f;
    const float from = bipolar ? 0.5f * (startAngle + endAngle) : startAngle;
    if (std::abs(angle - from) > 0.01f) {
        arc.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, juce::jmin(from, angle), juce::jmax(from, angle), true);
        g.setColour(lime);
        g.strokePath(arc, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour(juce::Colour(0xff123f31));
    g.fillEllipse(centre.x - radius + 9.0f, centre.y - radius + 9.0f, 2.0f * (radius - 9.0f), 2.0f * (radius - 9.0f));
    g.setColour(screenLine);
    g.drawEllipse(centre.x - radius + 9.0f, centre.y - radius + 9.0f, 2.0f * (radius - 9.0f), 2.0f * (radius - 9.0f), 1.4f);
    g.setColour(screenText);
    g.drawLine(centre.x + std::sin(angle) * radius * 0.2f, centre.y - std::cos(angle) * radius * 0.2f,
               centre.x + std::sin(angle) * (radius - 13.0f), centre.y - std::cos(angle) * (radius - 13.0f), 4.0f);
    drawText(g, label, {centre.x - 70.0f, centre.y + radius + 4.0f, 140.0f, 24.0f}, 18.0f, screenText);
    if (c->slider->hasKeyboardFocus(true)) {
        g.setColour(lime);
        g.drawEllipse(centre.x - radius - 6.0f, centre.y - radius - 6.0f, 2.0f * (radius + 6.0f), 2.0f * (radius + 6.0f), 1.6f);
    }
}

void ShiftyEditor::drawVoiceScreen(juce::Graphics& g) {
    const auto engine = plugin.engineMode();
    const bool lowLatency = plugin.classicLowLatency();
    if (engine != EngineMode::original)
        drawText(g, juce::String(engineName(engine)) + "   " + latencyText(engine, lowLatency, plugin.getSampleRate()),
                 {650, 247, 290, 30}, 19.0f, lime, juce::Justification::centredRight);

    const auto drawToggle = [&](juce::Rectangle<float> track, bool on) {
        g.setColour(on ? juce::Colour(0xff215d32) : juce::Colour(0xff123f31));
        g.fillRoundedRectangle(track, track.getHeight() * 0.5f);
        g.setColour(on ? lime : muted);
        g.drawRoundedRectangle(track, track.getHeight() * 0.5f, 1.5f);
        const float thumb = track.getHeight() - 8.0f;
        g.fillEllipse(on ? track.getRight() - thumb - 4.0f : track.getX() + 4.0f, track.getY() + 4.0f, thumb, thumb);
        drawText(g, on ? "ON" : "OFF", on ? track.withTrimmedRight(thumb + 6.0f) : track.withTrimmedLeft(thumb + 6.0f),
                 19.0f, on ? lime : screenText);
    };
    if (engine == EngineMode::original) {
        drawText(g, "ORIGINAL SOUND PRESERVED", {186, 258, 750, 34}, 26.0f, lime);
        g.setFont(juce::Font(juce::FontOptions(normalTypeface).withHeight(19.0f)));
        g.setColour(screenText);
        g.drawMultiLineText("Original sound and latency preserved. VOICE upgrades the engine; UNDO restores it.",196,322,730,juce::Justification::centred);
        drawText(g, "VOWEL COLOR", {184, originalVowelBounds.getY(), 116, originalVowelBounds.getHeight()}, 18.0f,
                 screenText, juce::Justification::centredLeft);
        drawToggle(originalVowelBounds, isOn("vowel"));
        const auto key = latestButtonBounds;
        g.setColour(ink.withAlpha(0.7f));
        g.fillRoundedRectangle(key.translated(0, 3.0f), 14.0f);
        g.setGradientFill(juce::ColourGradient(lime.brighter(latestButton->isMouseOver() ? 0.2f : 0.05f), key.getX(), key.getY(),
                                               lime.darker(0.1f), key.getX(), key.getBottom(), false));
        g.fillRoundedRectangle(key, 14.0f);
        g.setColour(ink.withAlpha(0.85f));
        g.drawRoundedRectangle(key, 14.0f, 2.2f);
        drawText(g, "USE LATEST SOUND", key, 22.0f, ink);
        if (latestButton->hasKeyboardFocus(true)) {
            g.setColour(lime);
            g.drawRoundedRectangle(key.expanded(4), 16.0f, 1.8f);
        }
        return;
    }

    // Left column: engine controls. Right column: CHARACTER and TALK macros.
    if (engine == EngineMode::talk || engine == EngineMode::mouth) {
        const bool talk = engine == EngineMode::talk;
        const float barY = talk ? 262.0f : 332.0f;
        drawText(g, talk ? "VOWEL" : "SHAPE", {184, barY - 12.0f, 110, 30}, 21.0f, screenText, juce::Justification::centredLeft);
        drawVowelBar(g, {310, barY, 280, 22}, valueOf("vowelMorph"), live.morph, talk);
        const auto voiceArea = talk ? voiceSetBounds : mouthVoiceSetBounds;
        drawText(g, "VOICE", {184, voiceArea.getY(), 110, voiceArea.getHeight()}, 21.0f, screenText, juce::Justification::centredLeft);
        drawSegments(g, voiceArea, {"HUMAN", "GROWL", "WOW"}, juce::roundToInt(valueOf("voiceSet")), 18.0f);
        if (talk) {
            g.setFont(juce::Font(juce::FontOptions(normalTypeface).withHeight(17.0f)));
            g.setColour(muted);
            g.drawMultiLineText("SHIFT resizes the vowel. FOCUS sets width, BITE resonance.",186,412,420);
        } else {
            drawText(g, "PITCH", {184, 250, 110, 30}, 21.0f, screenText, juce::Justification::centredLeft);
            g.setFont(juce::Font(juce::FontOptions(displayTypeface).withHeight(36.0f)));
            g.setColour(live.pitch > 0.0f ? lime : muted);
            g.drawText(textPitch > 0.0f ? juce::String(textPitch, 1) + " Hz" : juce::String("--"),
                             juce::Rectangle<int>(300, 244, 210, 44), juce::Justification::centredLeft, false);
            drawText(g, "CONFIDENCE " + juce::String(juce::roundToInt(textConfidence * 100.0f)) + "%",
                     {184, 288, 416, 26}, 19.0f, muted, juce::Justification::centredRight);
            g.setFont(juce::Font(juce::FontOptions(normalTypeface).withHeight(17.0f)));
            g.setColour(muted);
            g.drawMultiLineText("CHARACTER adds shape. SHIFT resizes it.",186,461,420);
        }
    } else {
        // CLASSIC
        drawText(g, "LOW LATENCY", {184, lowLatencyBounds.getY(), 116, lowLatencyBounds.getHeight()}, 18.0f,
                 screenText, juce::Justification::centredLeft);
        drawToggle(lowLatencyBounds, lowLatency);
        drawText(g, lowLatency ? "21 ms" : "43 ms", {490, lowLatencyBounds.getY(), 110, lowLatencyBounds.getHeight()},
                 19.0f, muted, juce::Justification::centredLeft);
        drawText(g, "VOWEL COLOR", {184, vowelSwitchBounds.getY(), 116, vowelSwitchBounds.getHeight()}, 18.0f,
                 screenText, juce::Justification::centredLeft);
        drawToggle(vowelSwitchBounds, isOn("vowel"));
        g.setFont(juce::Font(juce::FontOptions(normalTypeface).withHeight(17.0f)));
        g.setColour(muted);
        g.drawMultiLineText("CLASSIC reshapes the source. For plain saws, try DRIVE or TALK.",186,399,420);
    }
    drawScreenKnob(g, "character", "CHARACTER", {720.0f, 348.0f}, 38.0f);
    drawScreenKnob(g, "talk", "TALK", {870.0f, 348.0f}, 38.0f);
    g.setColour(screenLine.withAlpha(0.7f));
    g.drawVerticalLine(625, 262.0f, 470.0f);
}

void ShiftyEditor::drawDriveScreen(juce::Graphics& g) {
    const auto engine = plugin.engineMode();
    const bool original = engine == EngineMode::original;
    const int model = juce::jlimit(0, shifty::driveModelCount - 1, juce::roundToInt(valueOf("driveModel")));
    const float smash = valueOf("smash");
    // Keep the complete summary below the left curve, freeing SMASH's own heading row.
    drawText(g, juce::String(original ? "ORIGINAL DRIVE" : driveModelNames[model]) + "  " + formatValue("drive", valueOf("drive"))
                    + "    SMASH " + formatValue("smash", smash),
             {184, 460, 420, 26}, 19.0f, lime, juce::Justification::centredLeft);
    // Left: the model and its curve.
    drawText(g, "MODEL", {184, driveModelBounds.getY(), 104, driveModelBounds.getHeight()}, 21.0f, screenText,
             juce::Justification::centredLeft);
    // The original 0.4 sound keeps its own drive, so the selector is greyed out there.
    if (original) g.beginTransparencyLayer(0.45f);
    drawSegments(g, driveModelBounds, {"SOFT", "TAPE", "TUBE", "FUZZ"}, original ? -1 : model, 17.0f);
    if (original) g.endTransparencyLayer();
    if (plugin.isParameterLocked("driveModel"))
        drawPadlock(g, {driveModelBounds.getRight() - 2.0f, driveModelBounds.getY() - 2.0f, 26.0f, 44.0f}, true, screenText,
                    juce::Colour(0xff073828));

    // The static curve at the current drive (CHARACTER adds drive, as in the engine).
    const auto box = driveCurveBounds;
    g.setColour(juce::Colour(0xff123f31));
    g.fillRoundedRectangle(box, 8.0f);
    g.setColour(juce::Colour(0xff236944).withAlpha(0.6f));
    for (int i = 1; i < 4; ++i) {
        g.drawVerticalLine(juce::roundToInt(box.getX() + box.getWidth() * i / 4.0f), box.getY() + 4.0f, box.getBottom() - 4.0f);
        g.drawHorizontalLine(juce::roundToInt(box.getY() + box.getHeight() * i / 4.0f), box.getX() + 4.0f, box.getRight() - 4.0f);
    }
    g.setColour(screenLine);
    g.drawRoundedRectangle(box, 8.0f, 1.4f);
    const float drive = valueOf("drive");
    const float effective = original ? drive : drive + valueOf("character") * 0.35f * (1.0f - drive);
    juce::Path curve, line;
    std::array<float, 97> ys {};
    float peak = 1.0e-6f;
    for (size_t i = 0; i < ys.size(); ++i) {
        const float x = -1.0f + 2.0f * static_cast<float>(i) / static_cast<float>(ys.size() - 1);
        ys[i] = shifty::DriveStage::transferCurve(original ? 0 : model, x, effective);
        peak = juce::jmax(peak, std::abs(ys[i]));
    }
    // The shape at full height: the level is kept the same by the engine's compensation.
    const float scale = 1.0f / peak;
    for (size_t i = 0; i < ys.size(); ++i) {
        const float x = box.getX() + 6.0f + (box.getWidth() - 12.0f) * static_cast<float>(i) / static_cast<float>(ys.size() - 1);
        const float y = box.getCentreY() - (box.getHeight() * 0.5f - 6.0f) * juce::jlimit(-1.0f, 1.0f, ys[i] * scale);
        if (i == 0) curve.startNewSubPath(x, y);
        else curve.lineTo(x, y);
    }
    line.startNewSubPath(box.getX() + 6.0f, box.getBottom() - 6.0f);
    line.lineTo(box.getRight() - 6.0f, box.getY() + 6.0f);
    juce::Path dashed;
    const float dashes[] = {5.0f, 5.0f};
    juce::PathStrokeType(1.4f).createDashedStroke(dashed, line, dashes, 2);
    g.setColour(muted.withAlpha(0.7f));
    g.fillPath(dashed);
    g.setColour(effective > 0.001f ? neon : muted);
    g.strokePath(curve, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    drawText(g, "IN", {box.getRight() - 34.0f, box.getBottom() - 24.0f, 30.0f, 20.0f}, 14.0f, muted);
    drawText(g, "OUT", {box.getX() + 4.0f, box.getY() + 3.0f, 36.0f, 20.0f}, 14.0f, muted);

    static const char* descriptions[] = {
        "SOFT: gentle and smooth. Gets louder as DRIVE rises.",
        "TAPE: smooth and glued. Bright edges soften.",
        "TUBE: warm and round. Lows stay clean, loud notes swell.",
        "FUZZ: bold and gritty. Notes growl and spit." };
    juce::AttributedString description;
    description.append(original ? juce::String("Original DRIVE preserved. VOICE upgrades it; UNDO restores it.")
        : juce::String(descriptions[model]) + " DRIVE sets how hard.",
        juce::Font(juce::FontOptions(normalTypeface).withHeight(17.0f)), muted);
    juce::TextLayout descriptionLayout;
    descriptionLayout.createLayout(description, 252.0f);
    descriptionLayout.draw(g, {352.0f, box.getCentreY() - descriptionLayout.getHeight() * 0.5f,
                               252.0f, descriptionLayout.getHeight()});

    g.setColour(screenLine.withAlpha(0.7f));
    g.drawVerticalLine(625, 262.0f, 470.0f);

    // Right: BEFORE's SMASH heading and amount, above the live band meters.
    const bool on = smash > 0.0005f;
    drawText(g, "SMASH", {650, 254, 120, 30}, 21.0f, screenText, juce::Justification::centredLeft);
    drawText(g, on ? "AMOUNT " + juce::String(juce::roundToInt(smash * 100.0f)) + "%" : juce::String("OFF: USE THE STRIP KNOB"),
             {744, 254, 192, 30}, 15.0f, on ? lime : muted, juce::Justification::centredRight);
    static const char* bandNames[] = {"LOW", "MID", "HIGH"};
    const bool lowSafe = isOn("subSafe");
    const float engaged = juce::jlimit(0.0f, 1.0f, live.smashEngaged);
    for (size_t b = 0; b < 3; ++b) {
        const float y = 290.0f + static_cast<float>(b) * 25.0f;
        const juce::Rectangle<float> track {706.0f, y, 226.0f, 22.0f};
        drawText(g, bandNames[b], {650.0f, y - 1.0f, 54.0f, 25.0f}, 16.0f, screenText, juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xff123f31));
        g.fillRoundedRectangle(track, 8.5f);
        g.setColour(screenLine);
        g.drawRoundedRectangle(track, 8.5f, 1.2f);
        if (b == 0 && lowSafe) {
            drawText(g, "UNTOUCHED (SUB SAFE)", track, 13.0f, muted);
            continue;
        }
        g.setColour(muted.withAlpha(0.8f));
        g.drawVerticalLine(juce::roundToInt(track.getCentreX()), track.getY() + 2.0f, track.getBottom() - 2.0f);
        const float gainDb = juce::jlimit(-12.0f, 12.0f, live.smashGain[b]) * engaged;
        const float half = track.getWidth() * 0.5f - 3.0f;
        const float width = half * std::abs(gainDb) / 12.0f;
        if (width > 0.5f) {
            const auto fill = gainDb > 0.0f ? juce::Rectangle<float>(track.getCentreX(), track.getY() + 3.0f, width, track.getHeight() - 6.0f)
                                            : juce::Rectangle<float>(track.getCentreX() - width, track.getY() + 3.0f, width, track.getHeight() - 6.0f);
            g.setColour(gainDb > 0.0f ? lime : juce::Colour(0xffff8f67));
            g.fillRoundedRectangle(fill, 6.0f);
        }
    }
    drawText(g, "DOWN", {708, 363, 80, 22}, 13.0f, juce::Colour(0xffff8f67), juce::Justification::centredLeft);
    drawText(g, "0", {809, 363, 20, 22}, 13.0f, muted);
    drawText(g, "UP", {850, 363, 80, 22}, 13.0f, lime, juce::Justification::centredRight);
    drawScreenKnob(g, "smashTime", "TIME", smashTimeCentre, smashDetailRadius);
    drawScreenKnob(g, "smashBalance", "UP / DOWN", smashBalanceCentre, smashDetailRadius);
}

void ShiftyEditor::drawStripSmash(juce::Graphics& g) {
    // A thin moulded divider between the meters and SMASH.
    g.setColour(screenLine.withAlpha(0.55f));
    g.drawVerticalLine(800, 1020.0f, 1094.0f);
    const float smash = valueOf("smash");
    drawText(g, "SMASH", stripSmashLabelBounds, 23.0f, screenText, juce::Justification::centredLeft);
    drawScreenKnob(g, "smash", "", stripSmashCentre, stripSmashRadius);
    // The knob's hub lights with what SMASH is doing: the deepest band move right now.
    if (smash > 0.0005f) {
        float activity = 0.0f;
        for (size_t b = 1; b < 3; ++b) activity = juce::jmax(activity, std::abs(live.smashGain[b]));
        const float glow = juce::jlimit(0.0f, 1.0f, activity / 10.0f) * juce::jlimit(0.0f, 1.0f, live.smashEngaged);
        if (glow > 0.01f) {
            g.setColour(lime.withAlpha(0.18f + 0.5f * glow));
            g.fillEllipse(juce::Rectangle<float>(9.0f + 8.0f * glow, 9.0f + 8.0f * glow).withCentre(stripSmashCentre));
        }
    }
}

void ShiftyEditor::drawMotionScreen(juce::Graphics& g) {
    const auto engine = plugin.engineMode();
    drawSegments(g, motionTabBounds, {"LFO", "ENV", "YOI"}, static_cast<int>(motionTab), 19.0f);
    juce::String headline;
    if (motionTab == MotionTab::lfo) {
        const int target = engine == EngineMode::talk ? juce::roundToInt(valueOf("motionTarget")) : 0;
        headline = isOn("motionEnable") ? (target == 0 ? juce::String::fromUTF8("LFO → SHIFT") : target == 1 ? juce::String::fromUTF8("LFO → VOWEL") : juce::String::fromUTF8("LFO → BOTH"))
                                        : juce::String("MOTION IS OFF");
    } else if (motionTab == MotionTab::envelope) {
        headline = engine == EngineMode::talk ? "LEVEL MOVES THE VOWEL" : "LEVEL MOVES SHIFT";
    } else {
        headline = juce::String::fromUTF8("NOTE → SWEEP");
    }
    drawText(g, headline, {520, 247, 420, 42}, 19.0f, isOn("motionEnable") || motionTab != MotionTab::lfo ? lime : muted,
             juce::Justification::centredRight);

    if (motionTab == MotionTab::lfo) drawLfoTab(g);
    else if (engine == EngineMode::original)
        drawEngineNote(g, "ENV and YOI need the latest engine.\nVOICE > USE LATEST SOUND switches this original 0.4 sound; UNDO switches back.");
    else if (motionTab == MotionTab::envelope) drawEnvelopeTab(g);
    else drawYoiTab(g);
}

void ShiftyEditor::drawLfoTab(juce::Graphics& g) {
    const auto engine = plugin.engineMode();
    const juce::Rectangle<float> graph {237.0f, 307.0f, 691.0f, 103.0f};
    g.setColour(juce::Colour(0xff246d47).withAlpha(0.5f));
    for (int i = 0; i <= 20; ++i)
        g.drawVerticalLine(juce::roundToInt(graph.getX() + graph.getWidth() * i / 20.0f),
                           graph.getY(), graph.getBottom());
    for (int i = 0; i <= 4; ++i)
        g.drawHorizontalLine(juce::roundToInt(graph.getY() + graph.getHeight() * i / 4.0f),
                             graph.getX(), graph.getRight());

    const int shape = juce::jlimit(0, 3, juce::roundToInt(valueOf("motionShape")));
    const float depth = juce::jlimit(0.0f, 12.0f, valueOf("motionDepth"));
    juce::Path curve;
    for (int i = 0; i <= 256; ++i) {
        const float x = graph.getX() + graph.getWidth() * i / 256.0f;
        const float v = waveform(i * 2.0 / 256.0, shape) * depth / 12.0f;
        const float y = graph.getCentreY() - v * graph.getHeight() * 0.48f;
        if (i == 0) curve.startNewSubPath(x, y);
        else curve.lineTo(x, y);
    }
    const bool on = isOn("motionEnable");
    g.setColour(on ? neon : muted);
    g.strokePath(curve, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
    if (on && live.motionRunning) {
        // Live position on both drawn cycles.
        for (int cycle = 0; cycle < 2; ++cycle) {
            const float x = graph.getX() + graph.getWidth() * (live.lfoPhase + static_cast<float>(cycle)) / 2.0f;
            const float y = graph.getCentreY() - live.lfoValue * depth / 12.0f * graph.getHeight() * 0.48f;
            g.setColour(lime.withAlpha(0.35f));
            g.drawVerticalLine(juce::roundToInt(x), graph.getY(), graph.getBottom());
            g.setColour(lime);
            g.fillEllipse(x - 7.0f, y - 7.0f, 14.0f, 14.0f);
        }
    }
    drawText(g, "+12", {166, graph.getY() - 11.0f, 64, 28}, 19.0f, screenText);
    drawText(g, "0", {195, graph.getCentreY() - 11.0f, 35, 28}, 19.0f, screenText);
    drawText(g, "-12", {166, graph.getBottom() - 11.0f, 64, 28}, 19.0f, screenText);
    drawText(g, "0", {232, 417, 35, 24}, 19.0f, screenText);
    drawText(g, "2 CYCLES", {825, 417, 107, 24}, 19.0f, screenText);

    g.setColour(juce::Colour(0xff39a65b).withAlpha(0.9f));
    g.drawRoundedRectangle(juce::Rectangle<float>(170, 441, 781, 42), 6.0f, 1.0f);
    for (int i = 1; i < 5; ++i) g.drawVerticalLine(juce::roundToInt(lfoCells[i].getX()), 447.0f, 477.0f);
    static const char* shapeNames[] = {"SINE", "TRIANGLE", "RAMP UP", "RAMP DOWN"};
    drawText(g, shapeNames[shape], lfoCells[0].reduced(4.0f, 4.0f), 21.0f, screenText);
    if (isOn("motionSync")) {
        static const char* rateNames[] = {"1/16", "1/8", "1/4", "1/2", "1 BAR"};
        const int rate = juce::jlimit(0, 4, juce::roundToInt(valueOf("motionRate")));
        drawText(g, juce::String("RATE ") + rateNames[rate], lfoCells[1].reduced(4.0f, 4.0f), 21.0f, screenText);
    } else {
        drawText(g, "RATE", {336, 441, 60, 42}, 20.0f, screenText);
    }
    drawText(g, "DEPTH", {524, 441, 68, 42}, 20.0f, screenText);
    drawText(g, isOn("motionSync") ? "SYNC ON" : "SYNC OFF", lfoCells[3].reduced(4.0f, 4.0f), 20.0f,
             isOn("motionSync") ? lime : screenText);
    if (engine == EngineMode::talk) {
        static const char* targets[] = {"SHIFT", "VOWEL", "BOTH"};
        drawText(g, targets[juce::jlimit(0, 2, juce::roundToInt(valueOf("motionTarget")))],
                 lfoCells[4].reduced(4.0f, 4.0f), 20.0f, lime);
    } else {
        drawText(g, "SHIFT", lfoCells[4].reduced(4.0f, 4.0f), 20.0f, muted);
    }
}

void ShiftyEditor::drawEnvelopeTab(juce::Graphics& g) {
    const auto engine = plugin.engineMode();
    const float amount = valueOf("envAmount");
    // Meters: input level (follower) and what it moves.
    const juce::Rectangle<float> levelTrack {300, 304, 600, 26}, moveTrack {300, 360, 600, 26};
    drawText(g, "LEVEL", {184, 300, 110, 34}, 20.0f, screenText, juce::Justification::centredLeft);
    drawText(g, engine == EngineMode::talk ? "VOWEL" : "SHIFT", {184, 356, 110, 34}, 20.0f, screenText,
             juce::Justification::centredLeft);
    for (const auto& track : { levelTrack, moveTrack }) {
        g.setColour(juce::Colour(0xff123f31));
        g.fillRoundedRectangle(track, 13.0f);
        g.setColour(screenLine);
        g.drawRoundedRectangle(track, 13.0f, 1.4f);
    }
    g.setColour(neon);
    g.fillRoundedRectangle(levelTrack.withWidth(juce::jmax(26.0f, levelTrack.getWidth() * live.envelope)).reduced(3.0f), 10.0f);
    if (engine == EngineMode::talk) {
        const float x = moveTrack.getX() + 13.0f + (moveTrack.getWidth() - 26.0f) * juce::jlimit(0.0f, 4.0f, live.morph) / 4.0f;
        g.setColour(lime);
        g.fillEllipse(x - 11.0f, moveTrack.getCentreY() - 11.0f, 22.0f, 22.0f);
        for (int v = 0; v <= 4; ++v)
            drawText(g, vowelName(v), {moveTrack.getX() + 13.0f + (moveTrack.getWidth() - 26.0f) * v / 4.0f - 24.0f,
                                       moveTrack.getBottom() + 2.0f, 48.0f, 22.0f}, 16.0f, muted);
    } else {
        const float x = moveTrack.getCentreX() + moveTrack.getWidth() * 0.5f * juce::jlimit(-12.0f, 12.0f, live.shift) / 12.0f;
        g.setColour(lime);
        g.fillEllipse(x - 11.0f, moveTrack.getCentreY() - 11.0f, 22.0f, 22.0f);
        drawText(g, "-12", {moveTrack.getX() - 6.0f, moveTrack.getBottom() + 2.0f, 50.0f, 22.0f}, 16.0f, muted);
        drawText(g, "+12", {moveTrack.getRight() - 44.0f, moveTrack.getBottom() + 2.0f, 50.0f, 22.0f}, 16.0f, muted);
    }
    g.setColour(juce::Colour(0xff39a65b).withAlpha(0.9f));
    g.drawRoundedRectangle(juce::Rectangle<float>(170, 416, 781, 55), 6.0f, 1.0f);
    for (int i = 1; i < 3; ++i) g.drawVerticalLine(juce::roundToInt(envCells[i].getX()), 424.0f, 465.0f);
    drawText(g, "AMOUNT", {180, 420, 115, 46}, 20.0f, std::abs(amount) > 0.001f ? screenText : muted);
    drawText(g, "ATTACK", {450, 420, 105, 46}, 20.0f, screenText);
    drawText(g, "RELEASE", {710, 420, 108, 46}, 20.0f, screenText);
}

void ShiftyEditor::drawYoiTab(juce::Graphics& g) {
    const float from = valueOf("yoiFrom"), to = valueOf("yoiTo"), amount = valueOf("yoiAmount");
    // The sweep: FROM vowel -> TO vowel, eased, with the live position.
    const juce::Rectangle<float> area {300, 270, 560, 120};
    const auto boxFor = [](float x) { return juce::Rectangle<float>(x - 40.0f, 300.0f, 80.0f, 60.0f); };
    for (const auto& [x, value, label] : { std::tuple<float, float, const char*>{area.getX(), from, "FROM"},
                                           std::tuple<float, float, const char*>{area.getRight(), to, "TO"} }) {
        const auto box = boxFor(x);
        g.setColour(juce::Colour(0xff123f31));
        g.fillRoundedRectangle(box, 12.0f);
        g.setColour(amount > 0.001f ? lime : muted);
        g.drawRoundedRectangle(box, 12.0f, 1.8f);
        drawText(g, vowelLabel(value), box, 26.0f, amount > 0.001f ? lime : muted);
        drawText(g, label, {box.getX(), box.getBottom() + 2.0f, box.getWidth(), 22.0f}, 16.0f, muted);
    }
    juce::Path sweep;
    const float x0 = area.getX() + 44.0f, x1 = area.getRight() - 44.0f;
    for (int i = 0; i <= 64; ++i) {
        const float t = static_cast<float>(i) / 64.0f;
        const float eased = 1.0f - (1.0f - t) * (1.0f - t);
        const float x = x0 + (x1 - x0) * t;
        const float y = 360.0f - 60.0f * eased;
        if (i == 0) sweep.startNewSubPath(x, y);
        else sweep.lineTo(x, y);
    }
    g.setColour(amount > 0.001f ? neon : muted);
    g.strokePath(sweep, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (amount > 0.001f && live.yoi < 0.999f) {
        // live.yoi is the eased position; invert the ease for the dot's x.
        const float t = 1.0f - std::sqrt(juce::jmax(0.0f, 1.0f - live.yoi));
        g.setColour(lime);
        g.fillEllipse(x0 + (x1 - x0) * t - 8.0f, 360.0f - 60.0f * live.yoi - 8.0f, 16.0f, 16.0f);
    }
    drawText(g, "ON EVERY NEW NOTE", {area.getX() + 60.0f, 378.0f, area.getWidth() - 120.0f, 26.0f}, 16.0f, muted);

    g.setColour(juce::Colour(0xff39a65b).withAlpha(0.9f));
    g.drawRoundedRectangle(juce::Rectangle<float>(170, 416, 781, 55), 6.0f, 1.0f);
    for (int i = 1; i < 5; ++i) g.drawVerticalLine(juce::roundToInt(yoiCells[i].getX()), 424.0f, 465.0f);
    drawText(g, "AMOUNT", {176, 420, 84, 46}, 18.0f, screenText);
    drawCell(g, yoiCells[1], "FROM", vowelLabel(from), true);
    drawCell(g, yoiCells[2], "TO", vowelLabel(to), true);
    drawText(g, "TIME", {636, 420, 58, 46}, 18.0f, screenText);
    drawText(g, "SHIFT", {806, 420, 60, 46}, 18.0f, screenText);
}

bool ShiftyEditor::isFavorite(const juce::String& folder, const juce::String& name) const {
    const bool legacyName = folder.isEmpty() || folder == "Classic" || folder == "User";
    return favorites.contains(folder + "/" + name) || (legacyName && favorites.contains(name));
}

void ShiftyEditor::toggleFavorite(const juce::String& folder, const juce::String& name) {
    if (isFavorite(folder, name)) {
        favorites.removeString(folder + "/" + name);
        if (folder.isEmpty() || folder == "Classic" || folder == "User") favorites.removeString(name);
    } else {
        favorites.add(folder.isEmpty() ? name : folder + "/" + name);
    }
    if (favoritesFile != nullptr) {
        favoritesFile->setValue("favorites", favorites.joinIntoString("\n"));
        favoritesFile->saveIfNeeded();
    }
}

void ShiftyEditor::drawPresetsScreen(juce::Graphics& g) {
    if(savingPreset) {
        drawText(g,"SAVE USER PRESET",{277,250,554,42},23,screenText);
        drawText(g,"FOLDERS",saveFolderPickBounds,17,screenText);
        const auto message=saveFlow.reason.empty()?juce::String("Return or SAVE saves. Escape cancels.")
            :juce::String::fromUTF8(saveFlow.reason.c_str());
        const float artScale=static_cast<float>(getWidth())/shellWidth;
        juce::AttributedString text;
        text.append(message,vfd::ui::textFont(normalTypeface,14/artScale,14/artScale),screenText);
        juce::TextLayout layout;layout.createLayout(text,700);
        layout.draw(g,{210,400,700,50});
        drawText(g,"CANCEL",{752,451,150,42},19,screenText);
        vfd::ui::paintHeld(g,{752,451,150,42},cancelSaveButton->isDown());
        return;
    }
    const char* filters[]{"FACTORY","USER","FAV"};
    for(int i=0;i<3;++i) {
        if(static_cast<int>(presetFilter)==i) {
            g.setColour(lime.withAlpha(.17f));g.fillRoundedRectangle(presetFilterBounds[i],6);
            g.setColour(lime);g.drawRoundedRectangle(presetFilterBounds[i],6,1.3f);
        }
        drawText(g,filters[i],presetFilterBounds[i],21,screenText);
    }
    g.setColour(juce::Colour(0xff123f31));
    g.fillRoundedRectangle(folderChipBounds, 15.0f);
    g.setColour(presetFolderFilter.isEmpty() ? screenLine : lime);
    g.drawRoundedRectangle(folderChipBounds, 15.0f, 1.4f);
    drawText(g,(presetFolderFilter.isEmpty()?juce::String("ALL FOLDERS"):presetFolderFilter.toUpperCase())+juce::String::fromUTF8("  \xe2\x96\xbe"),
        folderChipBounds,19,presetFolderFilter.isEmpty() ? screenText : lime);
    if(presetItems.empty()) {
        juce::AttributedString text;
        text.append(emptyPresetMessageForTesting(),vfd::ui::textFont(normalTypeface,22),screenText);
        juce::TextLayout layout;layout.createLayout(text,700);layout.draw(g,{196,325,720,100});
    }
    for(int row=0;row<4;++row) {
        const int index=firstPreset+row;if(index>=(int)presetItems.size())break;
        const auto& item=presetItems[(size_t)index];
        const juce::Rectangle<float> area{183,presetListTop+row*presetRowHeight,749,presetRowHeight};
        if(selectedPreset==index) {g.setColour(lime.withAlpha(.18f));g.fillRoundedRectangle(area,5);}
        g.setColour(selectedPreset==index?lime:screenText);
        g.setFont(vfd::ui::textFont(normalTypeface,22));
        g.drawText(item.name,area.reduced(15,0).withTrimmedRight(220),juce::Justification::centredLeft,true);
        drawText(g,item.folder.toUpperCase(),{area.getRight()-250,area.getY(),210,area.getHeight()},16,
            muted,juce::Justification::centredRight);
        if(isFavorite(item.folder,item.name))drawFavoriteStar(g,{914,area.getCentreY()},10,true,lime);
    }
    g.setColour(lime.withAlpha(0.7f));
    g.drawHorizontalLine(442, 185.0f, 932.0f);
    juce::String count=juce::String((int)presetItems.size())+" presets";
    if(presetItems.size()>4)count<<"  "<<(firstPreset+1)<<juce::String::fromUTF8("–")<<juce::jmin((int)presetItems.size(),firstPreset+4);
    drawText(g,count,{193,446,400,34},18,muted,juce::Justification::centredLeft);
}

void ShiftyEditor::drawKnob(juce::Graphics& g, const char* id,
                            juce::Point<float> centre, float arcRadius,
                            float pointerRadius, bool large) {
    const auto* c = control(id);
    if (!c) return;
    const float lo = static_cast<float>(c->slider->getMinimum());
    const float hi = static_cast<float>(c->slider->getMaximum());
    const float fraction = hi > lo ? juce::jlimit(0.0f, 1.0f,
        (static_cast<float>(c->slider->getValue()) - lo) / (hi - lo)) : 0.0f;
    const float angle = startAngle + fraction * (endAngle - startAngle);
    if (fraction > 0.001f) {
        juce::Path arc;
        arc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                          startAngle, angle, true);
        g.setColour(lime.withAlpha(0.9f));
        g.strokePath(arc, juce::PathStrokeType(large ? 7.0f : 4.0f,
                                              juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
    }
    const float ux = std::sin(angle), uy = -std::cos(angle);
    const float x1 = centre.x + ux * pointerRadius * 0.27f;
    const float y1 = centre.y + uy * pointerRadius * 0.27f;
    const float x2 = centre.x + ux * pointerRadius;
    const float y2 = centre.y + uy * pointerRadius;
    const float thickness = large ? 11.0f : 6.5f;
    g.setColour(ink);
    g.drawLine(x1, y1, x2, y2, thickness);
    g.fillEllipse(x1 - thickness * 0.5f, y1 - thickness * 0.5f, thickness, thickness);
    g.fillEllipse(x2 - thickness * 0.5f, y2 - thickness * 0.5f, thickness, thickness);
    if (c->slider->hasKeyboardFocus(true)) {
        g.setColour(lime);
        g.drawEllipse(centre.x - arcRadius - 10.0f, centre.y - arcRadius - 10.0f,
                      2.0f * (arcRadius + 10.0f), 2.0f * (arcRadius + 10.0f), 2.0f);
    }
}

void ShiftyEditor::drawOutputKnob(juce::Graphics& g) {
    const auto* c = control("output");
    if (!c) return;
    const auto centre = outputKnobCentre;
    const auto circle = [centre](float radius) { return juce::Rectangle<float>(2.0f * radius, 2.0f * radius).withCentre(centre); };
    const auto socketColour = vfd::themeFor("SHIFTY").socket;
    // The recessed socket: the same moulding as the INFO key's.
    const auto socket = circle(outputSocketRadius);
    g.setColour(juce::Colours::black.withAlpha(0.44f));
    g.fillEllipse(socket.translated(0.0f, 2.0f));
    g.setGradientFill(juce::ColourGradient(socketColour.darker(0.5f), centre.x, socket.getY(),
                                          socketColour.brighter(0.32f), centre.x, socket.getBottom(), false));
    g.fillEllipse(socket);
    g.setColour(lime.withAlpha(0.25f));
    g.drawEllipse(socket.reduced(0.6f), 1.2f);
    // Level arc in the socket, measured from 0 dB (a small tick) to the setting.
    const float lo = static_cast<float>(c->slider->getMinimum()), hi = static_cast<float>(c->slider->getMaximum());
    const auto angleOf = [&](float value) { return startAngle + juce::jlimit(0.0f, 1.0f, (value - lo) / (hi - lo)) * (endAngle - startAngle); };
    const float zero = angleOf(0.0f), angle = angleOf(static_cast<float>(c->slider->getValue()));
    juce::Path track;
    track.addCentredArc(centre.x, centre.y, outputArcRadius, outputArcRadius, 0.0f, startAngle, endAngle, true);
    g.setColour(juce::Colour(0xff06291c).withAlpha(0.85f));
    g.strokePath(track, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (std::abs(angle - zero) > 0.01f) {
        juce::Path arc;
        arc.addCentredArc(centre.x, centre.y, outputArcRadius, outputArcRadius, 0.0f,
                          juce::jmin(zero, angle), juce::jmax(zero, angle), true);
        g.setColour(lime.withAlpha(0.9f));
        g.strokePath(arc, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    const auto onRim = [&](float a, float radius) { return centre + juce::Point<float>(std::sin(a), -std::cos(a)) * radius; };
    g.setColour(mint.withAlpha(0.8f));
    g.drawLine({ onRim(zero, outputArcRadius - 3.5f), onRim(zero, outputSocketRadius - 0.5f) }, 1.6f);
    // The cap: the same pale resin as the plate knobs.
    const auto cap = circle(outputCapRadius);
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.fillEllipse(cap.translated(0.0f, 2.0f));
    juce::ColourGradient resin(juce::Colour(0xfff4fbef), centre.x - outputCapRadius * 0.45f, cap.getY(),
                               juce::Colour(0xff9fbfa6), centre.x + outputCapRadius * 0.45f, cap.getBottom(), false);
    resin.addColour(0.45, juce::Colour(0xffdcebd8));
    g.setGradientFill(resin);
    g.fillEllipse(cap);
    g.setColour(ink.withAlpha(0.55f));
    g.drawEllipse(cap, 1.2f);
    g.setColour(juce::Colours::white.withAlpha(0.7f));
    g.drawEllipse(cap.reduced(2.0f), 1.0f);
    g.setColour(ink);
    g.drawLine({ onRim(angle, outputCapRadius * 0.3f), onRim(angle, outputCapRadius * 0.8f) }, 4.5f);
    for (const float radius : { outputCapRadius * 0.3f, outputCapRadius * 0.8f })
        g.fillEllipse(juce::Rectangle<float>(4.5f, 4.5f).withCentre(onRim(angle, radius)));
    // The name sits on the board with a shadow, like the value below it.
    g.setFont(juce::Font(juce::FontOptions(normalTypeface).withHeight(20.0f)).withExtraKerningFactor(0.06f));
    g.setColour(juce::Colour(0xff031a11).withAlpha(0.75f));
    g.drawText("OUTPUT", outputNameBounds.translated(0.0f, 1.5f), juce::Justification::centredRight, false);
    g.setColour(screenText);
    g.drawText("OUTPUT", outputNameBounds, juce::Justification::centredRight, false);
    if (c->slider->hasKeyboardFocus(true)) {
        g.setColour(lime);
        g.drawEllipse(socket.expanded(3.0f), 1.6f);
    }
}

void ShiftyEditor::drawControlPanel(juce::Graphics& g) {
    drawText(g, "SHIFT", {255, 542, 194, 51}, 43.0f, ink);
    drawText(g, "FOCUS", {566, 540, 158, 39}, 31.0f, ink);
    drawText(g, "BITE", {773, 540, 155, 39}, 31.0f, ink);
    drawText(g, "DRIVE", {565, 763, 159, 39}, 31.0f, ink);
    drawText(g, "MIX", {773, 763, 157, 39}, 31.0f, ink);
    drawKnob(g, "shift", {351.0f, 755.0f}, 159.0f, 74.0f, true);
    drawKnob(g, "focus", {646.0f, 647.0f}, 68.0f, 33.0f, false);
    drawKnob(g, "bite", {851.0f, 647.0f}, 68.0f, 33.0f, false);
    drawKnob(g, "drive", {646.0f, 870.0f}, 68.0f, 33.0f, false);
    drawKnob(g, "mix", {851.0f, 870.0f}, 68.0f, 33.0f, false);
    drawText(g, "-12", {181, 884, 76, 38}, 27.0f, ink);
    drawText(g, "+12", {445, 884, 78, 38}, 27.0f, ink);
    for (const auto& c : controls) {
        if (!c.lockButton) continue;
        const bool locked = plugin.isParameterLocked(c.id);
        drawKnobPadlock(g, c.id, locked);
        if (c.lockButton->hasKeyboardFocus(true)) {
            g.setColour(ink);
            g.drawRoundedRectangle(knobLockBounds(c.id), 5.0f, 1.7f);
        }
    }
}

void ShiftyEditor::drawUtilityPanel(juce::Graphics& g) {
    drawText(g, "SUB SAFE", {169, 1013, 147, 34}, 25.0f, screenText);
    if (isOn("subSafe")) {
        g.setColour(lime.withAlpha(0.62f));
        g.fillEllipse(191.0f, 1054.0f, 37.0f, 37.0f);
    } else {
        g.setColour(juce::Colour(0xff061e18).withAlpha(0.55f));
        g.fillEllipse(188.0f, 1052.0f, 43.0f, 43.0f);
    }

    // OUTPUT is the knob beside INFO; the meters share the strip with SMASH at its right end.
    constexpr int segments = meterSegments;
    for (int channel = 0; channel < 2; ++channel) {
        const float y = channel == 0 ? 1025.0f : 1065.0f;
        drawText(g, channel == 0 ? "L" : "R", {meterStart - 50.0f, y - 3.0f, 45.0f, 31.0f},
                 25.0f, screenText);
        const float peak = meterPeaks[static_cast<size_t>(channel)];
        for (int segment = 0; segment < segments; ++segment) {
            const bool lit = peak >= (segment + 1) / static_cast<float>(segments);
            juce::Colour colour = segment < segments / 2 ? lime :
                                  segment < segments * 6 / 7 ? juce::Colour(0xff79f1e7) :
                                                               juce::Colour(0xffff8f67);
            g.setColour(lit ? colour : juce::Colour(0xff104d37).withAlpha(0.7f));
            g.fillRect(juce::Rectangle<float>(meterStart + segment * 18.0f, y,
                                               14.0f, 22.0f));
        }
    }
    drawStripSmash(g);
    drawOutputKnob(g);

    // The footer plate, its bays and dividers are moulded into the shell art.
    const bool motionOn = isOn("motionEnable");
    const auto track = motionSwitchBounds;
    const float radius = track.getHeight() * 0.5f, thumb = track.getHeight() - 10.0f;
    drawText(g, "MOTION", {track.getX() - 5.0f, 1136.0f, track.getWidth() + 10.0f, 28.0f}, 22.0f, ink);
    g.setColour(motionOn ? juce::Colour(0xff134c29) : juce::Colour(0xff235442));
    g.fillRoundedRectangle(track, radius);
    g.setColour(motionOn ? lime : mint.withAlpha(0.8f));
    g.drawRoundedRectangle(track.reduced(1.0f), radius - 1.0f, 2.0f);
    const float thumbX = motionOn ? track.getRight() - 5.0f - thumb : track.getX() + 5.0f;
    g.setGradientFill(juce::ColourGradient(motionOn ? lime.brighter(0.2f) : mint, thumbX, track.getY() + 5.0f,
                                          motionOn ? lime : juce::Colour(0xff97c5a2), thumbX, track.getBottom() - 5.0f, false));
    g.fillEllipse(thumbX, track.getY() + 5.0f, thumb, thumb);
    const auto stateArea = motionOn ? track.withTrimmedRight(thumb + 10.0f) : track.withTrimmedLeft(thumb + 10.0f);
    drawText(g, motionOn ? "ON" : "OFF", stateArea, 24.0f, motionOn ? lime : mint);
    if (auto* s = controlSwitch("motionEnable")) {
        if (s->button->hasKeyboardFocus(true)) {
            g.setColour(ink);
            g.drawRoundedRectangle(track.expanded(4), radius + 4.0f, 2.0f);
        }
    }

    auto drawAction = [&](juce::Button& button, juce::Rectangle<float> area,
                          const char* label, float textSize, bool primary, bool enabled) {
        const auto face = primary ? lime : mint;
        g.setColour(ink.withAlpha(0.7f));
        g.fillRoundedRectangle(area.translated(0, 3.0f), 12.0f);
        g.setGradientFill(juce::ColourGradient(face.brighter(button.isMouseOver() ? 0.22f : 0.05f),
                                              area.getX(), area.getY(), face.darker(0.11f),
                                              area.getX(), area.getBottom(), false));
        g.fillRoundedRectangle(area, 12.0f);
        g.setColour(ink.withAlpha(0.85f));
        g.drawRoundedRectangle(area, 12.0f, 2.2f);
        drawText(g, label, primary ? area.withTrimmedLeft(28) : area.reduced(7.0f, 1.0f), textSize,
                 ink.withAlpha(enabled ? 1.0f : 0.4f));
        vfd::ui::paintHeld(g, area, button.isDown(), 12);
        if (button.hasKeyboardFocus(true)) {
            g.setColour(ink);
            g.drawRoundedRectangle(area.expanded(3), 14.0f, 1.8f);
        }
    };
    drawAction(*randomButton, randomBounds, "NEW", 29.0f, true, true);
    vfd::ui::drawDie(g, {randomBounds.getX()+9, randomBounds.getY()+17, 24,24}, lime, ink);
    drawAction(*locksButton, locksBounds, "LOCKS", 27.0f, false, true);
    int lockCount = plugin.isParameterLocked(ShiftyProcessor::engineLockId) ? 1 : 0;
    for (const auto& id : ShiftyProcessor::randomizableParameterIds())
        if (plugin.isParameterLocked(id)) ++lockCount;
    drawText(g, "NEW VARIATION", randomBounds.withY(1203.0f).withHeight(20.0f).expanded(14.0f, 0.0f), 15.5f, ink.withAlpha(0.82f));
    drawText(g, juce::String(lockCount) + " LOCKED", locksBounds.withY(1203.0f).withHeight(20.0f).expanded(14.0f, 0.0f),
             16.0f, ink.withAlpha(0.82f));
    drawAction(*undoButton, undoBounds, "UNDO", 19.0f, false, plugin.canUndo());
    drawAction(*redoButton, redoBounds, "REDO", 19.0f, false, plugin.canRedo());

    const bool bypassOn = isOn("bypass");
    g.setColour(bypassOn ? ink : ink.withAlpha(0.12f));
    g.fillRoundedRectangle(bypassBounds, 17.0f);
    g.setColour(ink.withAlpha(0.55f));
    g.drawRoundedRectangle(bypassBounds, 17.0f, 1.5f);
    drawText(g, bypassOn ? "BYPASS ON" : "BYPASS OFF", bypassBounds, 18.0f,
             bypassOn ? lime : ink);
    if (auto* s = controlSwitch("bypass")) {
        if (s->button->hasKeyboardFocus(true)) {
            g.setColour(ink);
            g.drawRoundedRectangle(bypassBounds.expanded(3), 19.0f, 1.8f);
        }
    }
}

void ShiftyEditor::timerCallback() {
    const bool visible=isShowing();
    const int poll=idlePolicy.pollIntervalMs(visible);
    if(getTimerInterval()!=poll)startTimer(poll);
    const auto now=vfd::ui::monotonicMs();
    if(toastUntil!=0 && now>=toastUntil){toast.clear();toastUntil=0;repaint(presetRowBounds().name);}
    undoButton->setEnabled(!savingPreset && plugin.canUndo());redoButton->setEnabled(!savingPreset && plugin.canRedo());
    juce::String lockSignature;
    for(const auto& id:ShiftyProcessor::randomizableParameterIds())lockSignature+=plugin.isParameterLocked(id)?"1":"0";
    lockSignature+=plugin.isParameterLocked(ShiftyProcessor::engineLockId)?"1":"0";
    const auto signature=soundSignature()+plugin.currentPresetFolder()+"/"+plugin.currentPresetName()+lockSignature;
    const bool changed=signature!=lastUiSignature;
    lastUiSignature=signature;
    if(changed){idlePolicy.userInput(now);syncLoadedPreset();updateValueLabels();updatePage();repaint();}
    // Polling remains cheap while hidden; transient maxima stay held until a visible read.
    if(!visible)return;
    if(!idlePolicy.awake(plugin.displayActivity(),now) && meterPeaks==std::array<float,2>{0,0} && juce::exactlyEqual(glowLevel,0.0f))return;
    auto next=plugin.display();next.engine=plugin.engineMode();
    if(!idlePolicy.markersMoving(plugin.displayActivity(),now)) {
        next.lfoPhase=live.lfoPhase;next.lfoValue=live.lfoValue;
        next.envelope=live.envelope;next.yoi=live.yoi;
        next.shift=live.shift;next.morph=live.morph;
        next.talk=live.talk;next.detected=live.detected;next.moved=live.moved;
    }
    bool textChanged=false;
    if(now-pitchReadAt>=100){pitchReadAt=now;textChanged=!juce::exactlyEqual(textPitch,next.pitch) || !juce::exactlyEqual(textConfidence,next.confidence);
        textPitch=next.pitch;textConfidence=next.confidence;}
    const bool displayChanged=next.engine!=live.engine || next.envelopeValid!=live.envelopeValid
        || next.detected!=live.detected || next.moved!=live.moved
        || next.talk.frequency!=live.talk.frequency || next.talk.bandwidth!=live.talk.bandwidth
        || next.talk.gain!=live.talk.gain || !juce::exactlyEqual(next.talk.body,live.talk.body)
        || !juce::exactlyEqual(next.shift,live.shift) || !juce::exactlyEqual(next.morph,live.morph) || !juce::exactlyEqual(next.lfoPhase,live.lfoPhase)
        || !juce::exactlyEqual(next.lfoValue,live.lfoValue) || !juce::exactlyEqual(next.envelope,live.envelope) || !juce::exactlyEqual(next.yoi,live.yoi)
        || next.smashGain!=live.smashGain || !juce::exactlyEqual(next.smashEngaged,live.smashEngaged) || textChanged;
    const bool engineChanged=next.engine!=live.engine;live=next;
    std::array<float,64> in{},out{};plugin.copySpectrum(in,out);
    const bool spectraChanged=in!=inputSpectrum || out!=outputSpectrum;inputSpectrum=in;outputSpectrum=out;
    const auto oldMeters=meterPeaks;
    for(int c=0;c<2;++c){auto& peak=meterPeaks[(size_t)c];peak=std::max(plugin.consumeOutputPeak(c),peak*.86f);if(peak<.0001f)peak=0;}
    const float oldGlow=glowLevel,oldShift=glowShift,oldVowel=glowVowel;
    const float outDb=juce::Decibels::gainToDecibels(juce::jmax(meterPeaks[0],meterPeaks[1]),-100.0f);
    const float target=isOn("bypass")?0.0f:juce::jlimit(0.0f,1.0f,(outDb+42)/36);
    glowLevel+=(target-glowLevel)*(target>glowLevel?.5f:.12f);if(glowLevel<.004f)glowLevel=0;
    if(glowLevel>0){glowShift+=(juce::jlimit(-12.0f,12.0f,live.shift)-glowShift)*.3f;glowVowel+=(live.morph-glowVowel)*.25f;}
    if(engineChanged)updatePage();
    if(!juce::exactlyEqual(glowLevel,oldGlow) || (glowLevel>0 && (!juce::exactlyEqual(oldShift,glowShift) || !juce::exactlyEqual(oldVowel,glowVowel))))repaint();
    else {
        if(displayChanged || spectraChanged)repaint(scaled({141,230,840,277}));
        if(oldMeters!=meterPeaks || displayChanged)repaint(scaled({141,1005,840,100}));
    }
}

void ShiftyEditor::refreshPresetList() {
    presetItems.clear();
    const auto query = presetSearch.getText().trim();
    const auto matches = [&query](const juce::String& name) { return query.isEmpty() || name.containsIgnoreCase(query); };
    const auto favoriteItem = [this](const PresetItem& item) { return isFavorite(item.folder, item.name); };
    if (presetFilter != PresetFilter::user) {
        const auto& bank = ShiftyProcessor::factoryPresets();
        for (size_t i = 0; i < bank.size(); ++i) {
            PresetItem item { bank[i].name, static_cast<int>(i), {}, bank[i].folder };
            if (!matches(item.name)) continue;
            if (presetFolderFilter.isNotEmpty() && item.folder != presetFolderFilter) continue;
            if (presetFilter == PresetFilter::favorites && !favoriteItem(item)) continue;
            presetItems.push_back(item);
        }
    }
    if (presetFilter != PresetFilter::factory) {
        const auto root = plugin.userPresetDirectory();
        for (const auto& file : plugin.userPresetFiles()) {
            const auto parent = file.getParentDirectory();
            PresetItem item { file.getFileNameWithoutExtension(), -1, file,
                              parent == root ? juce::String("User") : "User/" + parent.getFileName() };
            if (!matches(item.name)) continue;
            if (presetFolderFilter.isNotEmpty() && item.folder != presetFolderFilter
                && item.folder != "User/" + presetFolderFilter) continue;
            if (presetFilter == PresetFilter::favorites && !favoriteItem(item)) continue;
            presetItems.push_back(item);
        }
    }
    // The highlight marks the loaded sound when it is in the list; otherwise nothing is highlighted, and
    // the arrows start from the top (or the bottom, going back).
    selectedPreset = -1;
    firstPreset = 0;
    wheelRows = 0.0f;
    const auto currentFolder = plugin.currentPresetFolder(), currentName = plugin.currentPresetName();
    for (int i = 0; i < static_cast<int>(presetItems.size()); ++i) {
        const auto& item = presetItems[static_cast<size_t>(i)];
        if (item.folder == currentFolder && item.name == currentName) {
            selectedPreset = i;
            firstPreset = juce::jlimit(0, std::max(0, static_cast<int>(presetItems.size()) - 4), i - 1);
            break;
        }
    }
}

void ShiftyEditor::loadSelectedPreset() {
    if (savingPreset || selectedPreset < 0 || selectedPreset >= static_cast<int>(presetItems.size())) return;
    const auto& item = presetItems[static_cast<size_t>(selectedPreset)];
    if (item.factoryIndex >= 0) plugin.loadFactoryPreset(item.factoryIndex);
    else plugin.loadUserPreset(item.file);
    loadedSoundSignature = soundSignature();
    syncLoadedPreset();
    updateValueLabels();
    updatePage();
    repaint();
}

juce::String ShiftyEditor::presetItemForTesting(int index) const {
    if (!juce::isPositiveAndBelow(index, static_cast<int>(presetItems.size()))) return {};
    const auto& item = presetItems[static_cast<size_t>(index)];
    return item.folder + "/" + item.name;
}

int ShiftyEditor::indexOfLoadedPreset() const {
    const auto folder = plugin.currentPresetFolder(), name = plugin.currentPresetName();
    for (int i = 0; i < static_cast<int>(presetItems.size()); ++i)
        if (presetItems[static_cast<size_t>(i)].folder == folder && presetItems[static_cast<size_t>(i)].name == name)
            return i;
    return -1;
}

void ShiftyEditor::showSelectedRow() {
    // Scroll as little as possible to bring the highlighted row into the four shown.
    const int maxFirst = std::max(0, static_cast<int>(presetItems.size()) - 4);
    if (selectedPreset >= 0) {
        if (selectedPreset < firstPreset) firstPreset = selectedPreset;
        else if (selectedPreset >= firstPreset + 4) firstPreset = selectedPreset - 3;
    }
    firstPreset = juce::jlimit(0, maxFirst, firstPreset);
}

void ShiftyEditor::stepPreset(int direction) {
    if(savingPreset || direction==0)return;
    const auto bank=wholePresetBank();if(bank.empty())return;
    int anchor=-1;
    for(int i=0;i<(int)bank.size();++i)
        if(bank[(size_t)i].folder+"/"+bank[(size_t)i].name==plugin.currentPresetFolder()+"/"+plugin.currentPresetName())anchor=i;
    if(anchor<0 && selectedPreset>=0 && selectedPreset<(int)presetItems.size()) {
        const auto& selected=presetItems[(size_t)selectedPreset];
        for(int i=0;i<(int)bank.size();++i)if(bank[(size_t)i].folder==selected.folder && bank[(size_t)i].name==selected.name)anchor=i;
    }
    const int n=(int)bank.size();
    loadPresetItem(bank[(size_t)(anchor<0?(direction>0?0:n-1):(anchor+(direction>0?1:n-1))%n)]);
}

void ShiftyEditor::syncLoadedPreset() {
    const auto folder = plugin.currentPresetFolder(), name = plugin.currentPresetName();
    const auto key = folder + "/" + name;
    if (key == loadedKey) return;
    loadedKey = key;
    loadedIsSaved = isSavedPreset(folder, name);
    loadedSoundSignature = soundSignature();
    const auto tip = vfd::ui::presetTooltip(name,folder)+"\n"+engineName(plugin.engineMode())+juce::String::fromUTF8(" · ")+latencyText(plugin.engineMode(),plugin.classicLowLatency(),plugin.getSampleRate());
    presetNameButton->setTooltip(tip);presetDropdownButton->setTooltip(tip);
    // The highlight follows whatever loaded the sound (arrows, the die, a double-click, UNDO, the host).
    // A sound that is not in the list leaves it where it was, so the arrows go on from there.
    if (const int index = indexOfLoadedPreset(); index >= 0) {
        selectedPreset = index;
        showSelectedRow();
    }
    updateFavoriteButton();
}

bool ShiftyEditor::isSavedPreset(const juce::String& folder, const juce::String& name) const {
    if (name.isEmpty()) return false;
    if (ShiftyProcessor::factoryPresetIndex(folder, name) >= 0) return true;
    const auto file = juce::File::createLegalFileName(name) + ".shifty";
    // Sessions from 0.4 name a factory (now Classic) or top-level user preset without a folder.
    if (folder.isEmpty())
        return ShiftyProcessor::factoryPresetIndex("Classic", name) >= 0
            || plugin.userPresetDirectory().getChildFile(file).existsAsFile();
    if (folder == "User") return plugin.userPresetDirectory().getChildFile(file).existsAsFile();
    if (folder.startsWith("User/"))
        return plugin.userPresetDirectory().getChildFile(folder.fromFirstOccurrenceOf("User/", false, false))
                   .getChildFile(file).existsAsFile();
    return false;
}

void ShiftyEditor::updateFavoriteButton() {
    if (favoriteButton == nullptr) return;
    const bool favorite = loadedIsSaved && isFavorite(plugin.currentPresetFolder(), plugin.currentPresetName());
    favoriteButton->setEnabled(loadedIsSaved);
    favoriteButton->setMouseCursor(loadedIsSaved ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    favoriteButton->setTooltip(!loadedIsSaved ? "Only saved presets can be favorites. Use SAVE, then star it."
                               : favorite ? "Remove this preset from FAV" : "Add this preset to FAV");
}

void ShiftyEditor::loadRandomPreset() {
    if(savingPreset)return;
    auto bank=wholePresetBank();
    const auto key=plugin.currentPresetFolder()+"/"+plugin.currentPresetName();
    std::erase_if(bank,[&key](const auto& item){return item.folder+"/"+item.name==key;});
    if(bank.empty())return;
    loadPresetItem(bank[(size_t)presetDice.nextInt((int)bank.size())]);
}

vfd::ui::PresetRow ShiftyEditor::presetRowBounds() const {
    // Every page shares BEFORE's name/header baseline; only the name yields to a page heading.
    vfd::ui::PresetRow row;
    const bool hasHeading = page == Page::voice || page == Page::drive || page == Page::presets;
    const auto key = [this](float x, float width) {
        return scaled({x, 202, width, 42});
    };
    row.name = scaled({hasHeading ? 400.0f : 184.0f, 202,
                       hasHeading ? 226.0f : 442.0f, 42});
    row.dropdown = key(632, 42);
    row.shuffle = key(680, 42);
    row.previous = key(728, 42);
    row.next = key(776, 42);
    row.save = key(824, 68);
    row.fits = row.name.getWidth() > 0;
    return row;
}

juce::Rectangle<int> ShiftyEditor::favoriteBounds() const {
    return scaled(favoriteStarBounds);
}

juce::String ShiftyEditor::soundSignature() const {
    juce::MemoryBlock bytes;
    for (auto* p : plugin.getParameters()) { const float v = p->getValue(); bytes.append(&v,sizeof(v)); }
    return bytes.toBase64Encoding() + juce::String(static_cast<int>(plugin.engineMode())) + (plugin.classicLowLatency() ? "L" : "N");
}

void ShiftyEditor::drawPresetRow(juce::Graphics& g) {
    const auto r = presetRowBounds();
    if (page == Page::voice || page == Page::drive || page == Page::presets) {
        const auto heading = page == Page::voice ? "VOICE" : page == Page::drive ? "DRIVE" : "PRESETS";
        const float artScale = static_cast<float>(getWidth()) / shellWidth;
        g.setColour(screenText);
        g.setFont(juce::Font(juce::FontOptions(page == Page::presets ? normalTypeface : displayTypeface)
            .withHeight((page == Page::presets ? 35.0f : 32.0f) * artScale)));
        g.drawText(heading, scaled(page == Page::presets ? juce::Rectangle<float>{192,201,200,45}
                                                                       : juce::Rectangle<float>{184,202,200,42}),
                   juce::Justification::centredLeft, true);
    }
    const float zoom = static_cast<float>(getWidth()) / baseWidth;
    const float artScale = static_cast<float>(getWidth()) / shellWidth;
    auto name = plugin.currentPresetName();
    const bool fresh = name.startsWith(juce::String::fromUTF8("NEW · "));
    const bool edited=loadedIsSaved && loadedSoundSignature.isNotEmpty() && soundSignature()!=loadedSoundSignature && toast.isEmpty();
    if (toast.isNotEmpty()) name = toast;
    g.setColour(fresh || toast.isNotEmpty() ? lime : screenText);
    g.setFont(juce::Font(juce::FontOptions(displayTypeface).withHeight(32.0f * artScale)));
    auto nameBounds=r.name;
    if(edited){auto mark=nameBounds.removeFromRight(juce::roundToInt(12*zoom));g.drawText("*",mark,juce::Justification::centred,false);}
    g.drawText(name, nameBounds, juce::Justification::centredLeft,true);
    if(savingPreset) {
        g.setFont(juce::Font(juce::FontOptions(normalTypeface).withHeight(20.0f * artScale)));g.setColour(lime);
        g.drawText("SAVE",r.save,juce::Justification::centred,false);
        vfd::ui::paintHeld(g,r.save.toFloat(),savePresetButton->isDown());return;
    }
    g.setColour(screenText);
    g.setFont(juce::Font(juce::FontOptions(normalTypeface).withHeight(22.0f * artScale)));
    g.drawText(juce::String::fromUTF8("⌄"),r.dropdown.toFloat().translated(0, -5.0f * artScale),juce::Justification::centred,false);
    g.drawText(juce::String::fromUTF8("‹"),r.previous,juce::Justification::centred,false);
    g.drawText(juce::String::fromUTF8("›"),r.next,juce::Justification::centred,false);
    g.setColour(lime);
    g.setFont(juce::Font(juce::FontOptions(normalTypeface).withHeight(20.0f * artScale)));
    g.drawText("SAVE",r.save,juce::Justification::centred,false);
    vfd::ui::drawShuffle(g,r.shuffle.toFloat().reduced(6*zoom),screenText);
    const auto star = favoriteBounds().toFloat();
    if (!savingPreset) drawFavoriteStar(g,star.getCentre(),18.0f * artScale,
        loadedIsSaved && isFavorite(plugin.currentPresetFolder(),plugin.currentPresetName()),
        loadedIsSaved ? screenText : screenText.withAlpha(0.3f));
    for (auto* b : { presetNameButton.get(), presetDropdownButton.get(), randomPresetButton.get(),
                     previousPresetButton.get(), nextPresetButton.get(), savePresetButton.get(), favoriteButton.get() })
        if (b->isVisible()) vfd::ui::paintHeld(g,b->getBounds().toFloat(),b->isDown());
}

std::vector<ShiftyEditor::PresetItem> ShiftyEditor::wholePresetBank() const {
    std::vector<PresetItem> items;
    const auto& bank = ShiftyProcessor::factoryPresets();
    for (size_t i=0;i<bank.size();++i) items.push_back({bank[i].name,static_cast<int>(i),{},bank[i].folder});
    const auto root = plugin.userPresetDirectory();
    for (const auto& f : plugin.userPresetFiles())
        items.push_back({ f.getFileNameWithoutExtension(),-1,f,
            f.getParentDirectory()==root ? juce::String("User") : "User/"+f.getParentDirectory().getFileName() });
    return items;
}
void ShiftyEditor::loadPresetItem(const PresetItem& item) {
    if (savingPreset) return;
    if (item.factoryIndex>=0) plugin.loadFactoryPreset(item.factoryIndex); else if (!plugin.loadUserPreset(item.file)) return;
    loadedSoundSignature = soundSignature();
    syncLoadedPreset(); updateValueLabels(); updatePage(); idlePolicy.userInput(vfd::ui::monotonicMs()); repaint();
}
juce::PopupMenu ShiftyEditor::createPresetMenu() {
    juce::PopupMenu menu; menu.setLookAndFeel(menuLook.get());
    const auto items = wholePresetBank();
    for (const auto& folder : factoryFolders()) {
        juce::PopupMenu group; group.setLookAndFeel(menuLook.get());
        for (int i=0;i<(int)items.size();++i) if (items[(size_t)i].factoryIndex>=0 && items[(size_t)i].folder==folder)
            group.addItem(i+1,items[(size_t)i].name,true,items[(size_t)i].folder==plugin.currentPresetFolder() && items[(size_t)i].name==plugin.currentPresetName());
        menu.addSubMenu(folder,group);
    }
    juce::PopupMenu user; user.setLookAndFeel(menuLook.get());
    bool any=false;
    for(int i=0;i<(int)items.size();++i) if(items[(size_t)i].factoryIndex<0) {
        any=true;
        if(items[(size_t)i].folder=="User") user.addItem(i+1,items[(size_t)i].name,true,items[(size_t)i].folder==plugin.currentPresetFolder() && items[(size_t)i].name==plugin.currentPresetName());
    }
    for(const auto& folder:plugin.userPresetFolders()) {
        juce::PopupMenu group; group.setLookAndFeel(menuLook.get());
        for(int i=0;i<(int)items.size();++i) if(items[(size_t)i].factoryIndex<0 && items[(size_t)i].folder=="User/"+folder)
            group.addItem(i+1,items[(size_t)i].name,true,items[(size_t)i].folder==plugin.currentPresetFolder() && items[(size_t)i].name==plugin.currentPresetName());
        if(group.getNumItems()>0) user.addSubMenu(folder,group);
    }
    if(!any) user.addItem(9001,"No saved presets yet. Use SAVE.",false);
    menu.addSeparator(); menu.addSubMenu("USER",user); menu.addSeparator();
    menu.addItem(10001,juce::String::fromUTF8("Save preset…")); menu.addItem(10002,"Show presets folder");
    return menu;
}
void ShiftyEditor::showPresetMenu() {
    if(savingPreset)return;
    const auto items=wholePresetBank();
    createPresetMenu().showMenuAsync(vfd::ui::menuOptions(*presetNameButton),
        [keepLook=menuLook, safe=juce::Component::SafePointer<ShiftyEditor>(this),items](int id) {
            if(!safe || safe->savingPreset)return;
            if(id==10001)safe->beginPresetSave();
            else if(id==10002)vfd::ui::revealPresetFolder(safe->plugin.userPresetDirectory());
            else if(juce::isPositiveAndBelow(id-1,(int)items.size()))safe->loadPresetItem(items[(size_t)(id-1)]);
        });
}

vfd::ui::SaveBackend ShiftyEditor::saveBackend() {
    const auto folder=presetFolderEditor.getText().trim();
    const bool valid=folder.isEmpty() || (!juce::File::isAbsolutePath(folder) && !folder.containsAnyOf("/\\:")
        && !folder.startsWithChar('.') && cleanFolderName(folder)==folder);
    if(!valid) return { [](const std::string&) { return false; }, [](const std::string&,bool) {
        return vfd::ui::WriteResult{false,"Use one folder name without dots or slashes."}; } };
    const auto snapshot=pendingSaveState;
    return vfd::ui::presetFileBackend(
        [keepLook=menuLook, safe=juce::Component::SafePointer<ShiftyEditor>(this),folder](const juce::String& name) {
            return safe ? safe->plugin.userPresetFile(name,folder) : juce::File();
        },
        [snapshot,folder](const juce::String& name) {
            juce::MemoryBlock bytes;
            if (juce::File::createLegalFileName(name.trim()).isEmpty()) return bytes;
            if (auto xml=juce::AudioProcessor::getXmlFromBinary(snapshot.getData(),(int)snapshot.getSize())) {
                auto tree=juce::ValueTree::fromXml(*xml);
                tree.setProperty("presetName",name.trim(),nullptr);
                tree.setProperty("presetFolder",folder.isEmpty()?juce::String("User"):"User/"+folder,nullptr);
                if(auto saved=tree.createXml())juce::AudioProcessor::copyXmlToBinary(*saved,bytes);
            }
            return bytes;
        });
}
void ShiftyEditor::completeSaveFlow() {
    const auto reason=juce::String::fromUTF8(saveFlow.reason.c_str());
    presetNameEditor.setTooltip(reason);presetFolderEditor.setTooltip(reason);
    if(saveFlow.stage==vfd::ui::SaveStage::saved) {
        const auto name=juce::String::fromUTF8(saveFlow.savedName.c_str());
        const auto folder=presetFolderEditor.getText().trim();
        plugin.completePresetSave(name,folder);
        loadedSoundSignature=soundSignature(); savingPreset=false;
        presetFilter=PresetFilter::user; presetFolderFilter=folder;
        presetSearch.setText({},false);refreshPresetList();syncLoadedPreset();
        toast="Saved";toastUntil=vfd::ui::monotonicMs()+1800;
        updatePage();if(isShowing())grabKeyboardFocus();
    }
    repaint();
}
void ShiftyEditor::chooseSaveCollisionForTesting(vfd::ui::CollisionChoice choice) {
    saveFlow.choose(choice,saveBackend()); completeSaveFlow();
}

juce::String ShiftyEditor::emptyPresetMessageForTesting() const {
    if(!presetItems.empty())return {};
    if(presetFilter==PresetFilter::user && presetSearch.getText().trim().isEmpty())
        return "No saved presets yet. Use SAVE.";
    return "No presets match. Clear the search or choose ALL FOLDERS.";
}

void ShiftyEditor::mouseMove(const juce::MouseEvent& e) {
    const auto p=designPoint(e.position);
    if(page==Page::presets && p.y>=presetListTop && p.y<presetListBottom) {
        const int index=firstPreset+(int)((p.y-presetListTop)/presetRowHeight);
        if(juce::isPositiveAndBelow(index,(int)presetItems.size())) {
            const auto& item=presetItems[(size_t)index];setTooltip(vfd::ui::presetTooltip(item.name,item.folder));return;
        }
    }
    setTooltip({});
}

void ShiftyEditor::addPaintedKeys() {
    const auto add=[this](const juce::String& name,juce::Rectangle<float> art,std::function<void()> action,std::function<bool()> visible,bool menu=false) {
        auto b=std::make_unique<InvisibleAction>();b->setName(name);b->setTooltip(name);
        if(menu)vfd::ui::openMenuOnPress(*b);
        b->onClick=[keepLook=menuLook, safe=juce::Component::SafePointer<ShiftyEditor>(this),action,menu] {
            if(!safe || safe->savingPreset)return;
            safe->idlePolicy.userInput(vfd::ui::monotonicMs());
            if(menu)juce::MessageManager::callAsync([safe,action]{if(safe)action();});else action();
            safe->updatePage();safe->repaint();
        };
        if(name.startsWith("Engine "))b->onContextMenu=[this]{showEngineLockMenu();};
        else if(name.startsWith("Drive model "))b->onContextMenu=[this]{showParameterLockMenu("driveModel",this);};
        else if(name.startsWith("Voice "))b->onContextMenu=[this]{showParameterLockMenu("voiceSet",this);};
        addAndMakeVisible(*b);paintedKeys.push_back({art,std::move(b),std::move(visible)});
    };
    const char* pages[]{"SOUND","VOICE","DRIVE","MOTION","PRESETS"};
    for(int i=0;i<5;++i)add(pages[i],pageTabs[i],[this,i]{page=static_cast<Page>(i);},[]{return true;});
    for(int i=0;i<3;++i)add(juce::String("Motion tab ")+juce::String(i),motionTabBounds.withWidth(110).translated(i*110,0),
        [this,i]{motionTab=static_cast<MotionTab>(i);},[this]{return page==Page::motion;});
    for(int i=0;i<3;++i)add(juce::String("Engine ")+engineName(i==0?EngineMode::talk:i==1?EngineMode::mouth:EngineMode::classic),
        engineSelectorBounds.withWidth(engineSelectorBounds.getWidth()/3).translated(i*engineSelectorBounds.getWidth()/3,0),
        [this,i]{plugin.setEngine(i==0?EngineMode::talk:i==1?EngineMode::mouth:EngineMode::classic,plugin.classicLowLatency());},
        [this]{return page==Page::sound && plugin.engineMode()!=EngineMode::original;});
    add("Engine upgrade",engineSelectorBounds,[this]{plugin.useLatestSound();},[this]{return page==Page::sound && plugin.engineMode()==EngineMode::original;});
    for(int i=0;i<4;++i)add(juce::String("Drive model ")+driveModelNames[i],driveModelBounds.withWidth(driveModelBounds.getWidth()/4).translated(i*driveModelBounds.getWidth()/4,0),
        [this,i]{setParameter("driveModel",(float)i);},[this]{return page==Page::drive && plugin.engineMode()!=EngineMode::original;});
    for(int i=0;i<3;++i)for(bool mouth:{false,true}) {
        const auto area=mouth?mouthVoiceSetBounds:voiceSetBounds;
        add(juce::String("Voice ")+juce::String(i),area.withWidth(100).translated(i*100,0),[this,i]{setParameter("voiceSet",(float)i);},
            [this,mouth]{return page==Page::voice && plugin.engineMode()==(mouth?EngineMode::mouth:EngineMode::talk);});
    }
    add("Low latency",lowLatencyBounds,[this]{plugin.setEngine(EngineMode::classic,!plugin.classicLowLatency());},[this]{return page==Page::voice && plugin.engineMode()==EngineMode::classic;});
    add("LFO shape",lfoCells[0],[this]{showShapeMenu();},[this]{return page==Page::motion && motionTab==MotionTab::lfo;},true);
    add("LFO rate",lfoCells[1],[this]{showRateMenu();},[this]{return page==Page::motion && motionTab==MotionTab::lfo && isOn("motionSync");},true);
    add("Motion target",lfoCells[4],[this]{showTargetMenu();},[this]{return page==Page::motion && motionTab==MotionTab::lfo && plugin.engineMode()==EngineMode::talk;},true);
    for(int i=1;i<=2;++i)add(i==1?"YOI from":"YOI to",yoiCells[i],[this,i]{showVowelMenu(i==1?"yoiFrom":"yoiTo");},
        [this]{return page==Page::motion && motionTab==MotionTab::yoi && plugin.engineMode()!=EngineMode::original;},true);
    add("All folders",folderChipBounds,[this]{showFolderMenu();},[this]{return page==Page::presets;},true);
    for(int row=0;row<4;++row)add("Row favourite "+juce::String(row),{890,presetListTop+row*presetRowHeight,42,presetRowHeight},
        [this,row]{const int i=firstPreset+row;if(juce::isPositiveAndBelow(i,(int)presetItems.size())) {
            const auto& item=presetItems[(size_t)i];toggleFavorite(item.folder,item.name);updateFavoriteButton();selectedPreset=i;
        }},[this,row]{return page==Page::presets && firstPreset+row<(int)presetItems.size();});
    for(int i=0;i<3;++i)add(i==0?"Factory presets":i==1?"User presets":"Favourite presets",presetFilterBounds[i],
        [this,i]{presetFilter=static_cast<PresetFilter>(i);presetFolderFilter={};refreshPresetList();},[this]{return page==Page::presets;});
}

void ShiftyEditor::beginPresetSave() {
    if(savingPreset){finishPresetSave();return;}
    savingPreset=true;page=Page::presets;saveFlow={};
    plugin.getStateInformation(pendingSaveState);
    presetNameEditor.setText(plugin.currentPresetName(),false);
    const auto folder=plugin.currentPresetFolder();
    presetFolderEditor.setText(folder.startsWith("User/")?folder.substring(5):juce::String(),false);
    updatePage();presetNameEditor.grabKeyboardFocus();presetNameEditor.selectAll();repaint();
}
void ShiftyEditor::finishPresetSave() {
    if(!savingPreset || saveFlow.stage==vfd::ui::SaveStage::collision)return;
    saveFlow.name=presetNameEditor.getText().trim().toStdString();saveFlow.submit(saveBackend());
    if(saveFlow.stage==vfd::ui::SaveStage::collision) {
        juce::PopupMenu menu;menu.setLookAndFeel(menuLook.get());
        menu.addItem(1,"Replace");menu.addItem(2,"Save a copy");menu.addItem(3,"Cancel");
        menu.showMenuAsync(vfd::ui::menuOptions(presetNameEditor).withInitiallySelectedItem(2),
            [keepLook=menuLook, safe=juce::Component::SafePointer<ShiftyEditor>(this)](int result){
                if(!safe || !safe->savingPreset)return;
                safe->saveFlow.choose(result==1?vfd::ui::CollisionChoice::replace:result==2?vfd::ui::CollisionChoice::copy:vfd::ui::CollisionChoice::cancel,safe->saveBackend());
                safe->completeSaveFlow();
            });
    }
    completeSaveFlow();
}

juce::PopupMenu::Options ShiftyEditor::menuOptions(const juce::String& anchor) {
    // Drop down from the clicked control. Targeting only the editor hangs the menu below the
    // whole window, under the plugin's bottom-left corner.
    const auto area = scaled(menuAnchor(anchor));
    return juce::PopupMenu::Options().withTargetComponent(this)
                                     .withTargetScreenArea(localAreaToGlobal(area))
                                     .withMinimumWidth(area.getWidth());
}

void ShiftyEditor::showShapeMenu() {
    juce::PopupMenu menu;
    menu.setLookAndFeel(menuLook.get());
    const char* names[] = {"Sine", "Triangle", "Ramp Up", "Ramp Down"};
    for (int i = 0; i < 4; ++i)
        menu.addItem(i + 1, names[i], true, juce::roundToInt(valueOf("motionShape")) == i);
    menu.addSeparator();
    menu.addItem(100, "Lock (RANDOM and presets leave it alone)", true, plugin.isParameterLocked("motionShape"));
    menu.showMenuAsync(menuOptions("shape"),
        [keepLook = menuLook, safe = juce::Component::SafePointer<ShiftyEditor>(this)](int result) {
            if (safe == nullptr) return;
            if (result == 100) safe->plugin.setParameterLocked("motionShape",
                !safe->plugin.isParameterLocked("motionShape"));
            else if (result > 0) safe->setParameter("motionShape", result - 1.0f);
            safe->repaint();
        });
}

void ShiftyEditor::showRateMenu() {
    juce::PopupMenu menu;
    menu.setLookAndFeel(menuLook.get());
    const char* names[] = {"1/16", "1/8", "1/4", "1/2", "1 Bar"};
    for (int i = 0; i < 5; ++i)
        menu.addItem(i + 1, names[i], true, juce::roundToInt(valueOf("motionRate")) == i);
    menu.addSeparator();
    menu.addItem(100, "Lock (RANDOM and presets leave it alone)", true, plugin.isParameterLocked("motionRate"));
    menu.showMenuAsync(menuOptions("rate"),
        [keepLook = menuLook, safe = juce::Component::SafePointer<ShiftyEditor>(this)](int result) {
            if (safe == nullptr) return;
            if (result == 100) safe->plugin.setParameterLocked("motionRate",
                !safe->plugin.isParameterLocked("motionRate"));
            else if (result > 0) safe->setParameter("motionRate", result - 1.0f);
            safe->repaint();
        });
}

void ShiftyEditor::showTargetMenu() {
    juce::PopupMenu menu;
    menu.setLookAndFeel(menuLook.get());
    const char* names[] = {"Shift (formant size)", "Vowel", "Shift and vowel"};
    for (int i = 0; i < 3; ++i)
        menu.addItem(i + 1, names[i], true, juce::roundToInt(valueOf("motionTarget")) == i);
    menu.addSeparator();
    menu.addItem(100, "Lock (RANDOM and presets leave it alone)", true, plugin.isParameterLocked("motionTarget"));
    menu.showMenuAsync(menuOptions("target"),
        [keepLook = menuLook, safe = juce::Component::SafePointer<ShiftyEditor>(this)](int result) {
            if (safe == nullptr) return;
            if (result == 100) safe->plugin.setParameterLocked("motionTarget", !safe->plugin.isParameterLocked("motionTarget"));
            else if (result > 0) safe->setParameter("motionTarget", result - 1.0f);
            safe->repaint();
        });
}

void ShiftyEditor::showVowelMenu(const char* id) {
    juce::PopupMenu menu;
    menu.setLookAndFeel(menuLook.get());
    for (int i = 0; i < 5; ++i)
        menu.addItem(i + 1, vowelName(i), true, juce::roundToInt(valueOf(id)) == i);
    menu.addSeparator();
    menu.addItem(100, "Lock (RANDOM and presets leave it alone)", true, plugin.isParameterLocked(id));
    menu.showMenuAsync(menuOptions(id),
        [keepLook = menuLook, safe = juce::Component::SafePointer<ShiftyEditor>(this), parameterId = juce::String(id)](int result) {
            if (safe == nullptr) return;
            if (result == 100) safe->plugin.setParameterLocked(parameterId, !safe->plugin.isParameterLocked(parameterId));
            else if (result > 0) safe->setParameter(parameterId.toRawUTF8(), result - 1.0f);
            safe->repaint();
        });
}

void ShiftyEditor::showFolderMenu() {
    juce::PopupMenu menu;
    menu.setLookAndFeel(menuLook.get());
    juce::StringArray folders;
    if (presetFilter != PresetFilter::user)
        folders.addArray(factoryFolders());
    if (presetFilter != PresetFilter::factory)
        for (const auto& folder : plugin.userPresetFolders()) folders.add(folder);
    menu.addItem(1, "All folders", true, presetFolderFilter.isEmpty());
    for (int i = 0; i < folders.size(); ++i)
        menu.addItem(i + 2, folders[i], true, presetFolderFilter == folders[i]);
    menu.showMenuAsync(menuOptions("folder"),
        [keepLook = menuLook, safe = juce::Component::SafePointer<ShiftyEditor>(this), folders](int result) {
            if (safe == nullptr || result <= 0) return;
            safe->presetFolderFilter = result == 1 ? juce::String() : folders[result - 2];
            safe->refreshPresetList();
            safe->updatePage();safe->repaint();
        });
}

void ShiftyEditor::showSaveFolderMenu() {
    juce::PopupMenu menu;
    menu.setLookAndFeel(menuLook.get());
    const auto folders = plugin.userPresetFolders();
    menu.addItem(1, "No folder (top level)");
    for (int i = 0; i < folders.size(); ++i) menu.addItem(i + 2, folders[i]);
    menu.addSeparator();
    menu.addItem(1000, "New folder: type its name in the folder field", false, false);
    menu.showMenuAsync(menuOptions("saveFolder"),
        [keepLook = menuLook, safe = juce::Component::SafePointer<ShiftyEditor>(this), folders](int result) {
            if (safe == nullptr || result <= 0 || result >= 1000) return;
            safe->presetFolderEditor.setText(result == 1 ? juce::String() : folders[result - 2], juce::dontSendNotification);
            safe->repaint();
        });
}

juce::PopupMenu ShiftyEditor::createSizeMenu() const {
    juce::PopupMenu menu;
    menu.setLookAndFeel(menuLook.get());
    juce::Rectangle<int> userArea;
    const auto& displays = juce::Desktop::getInstance().getDisplays();
    if (const auto* display = isShowing() ? displays.getDisplayForRect(getScreenBounds()) : displays.getPrimaryDisplay())
        userArea = display->userBounds.toNearestInt();
    menu.addSectionHeader("Size");
    vfd::ui::addSizeMenuItems(menu,sizeFor(1.0),userArea,juce::roundToInt(100.0*getWidth()/baseWidth));
    return menu;
}

void ShiftyEditor::applyScale(double scale) {
    idlePolicy.userInput(vfd::ui::monotonicMs());
    const auto size = sizeFor(scale);
    setSize(size.x, size.y);
    plugin.setEditorScale(scale);
}

void ShiftyEditor::showSizeMenu() {
    createSizeMenu().showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(),
        [keepLook = menuLook, safe = juce::Component::SafePointer<ShiftyEditor>(this)](int result) {
            if (safe == nullptr || result <= 0) return;
            if(result==1000) {
                const auto* d=juce::Desktop::getInstance().getDisplays().getDisplayForRect(safe->getScreenBounds());
                if(d) {const int fit=vfd::ui::largestFittingSize(sizeFor(1.0),d->userBounds.toNearestInt());if(fit>0)safe->applyScale(fit/100.0);}
            } else if(result==90 || result==100 || result==125 || result==150)safe->applyScale(result/100.0);
        });
}

void ShiftyEditor::showParameterLockMenu(const juce::String& id, juce::Component* target) {
    juce::PopupMenu menu;
    menu.setLookAndFeel(menuLook.get());
    if (auto* parameter = plugin.parameters().getParameter(id))
        menu.addSectionHeader(parameter->getName(80));
    menu.addItem(1, "Lock (RANDOM and presets leave it alone)", true, plugin.isParameterLocked(id));
    menu.addItem(2, "All randomization locks...");
    menu.addItem(3, "Reset to default");
    if (id == "drive") {
        // The DRIVE knob also offers its model, so it can be changed from any page.
        menu.addSectionHeader("Drive model");
        const int model = juce::roundToInt(valueOf("driveModel"));
        for (int m = 0; m < shifty::driveModelCount; ++m)
            menu.addItem(10 + m, driveModelMenuNames[m], true, model == m);
    }
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(target).withMousePosition(),
        [keepLook = menuLook, safe = juce::Component::SafePointer<ShiftyEditor>(this), id](int result) {
            if (safe == nullptr) return;
            if (result == 1) safe->plugin.setParameterLocked(id, !safe->plugin.isParameterLocked(id));
            else if (result == 2) safe->showLocksMenu();
            else if (result == 3) { if (auto* p = safe->plugin.parameters().getParameter(id)) safe->setParameter(id.toRawUTF8(), p->convertFrom0to1(p->getDefaultValue())); }
            else if (result >= 10 && result < 10 + shifty::driveModelCount) safe->setParameter("driveModel", static_cast<float>(result - 10));
            safe->repaint();
        });
}

void ShiftyEditor::showEngineLockMenu() {
    juce::PopupMenu menu;
    menu.setLookAndFeel(menuLook.get());
    menu.addSectionHeader("Engine");
    menu.addItem(1, "Lock (RANDOM and presets leave it alone)", true, plugin.isParameterLocked(ShiftyProcessor::engineLockId));
    menu.addItem(2, "All randomization locks...");
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(),
        [keepLook = menuLook, safe = juce::Component::SafePointer<ShiftyEditor>(this)](int result) {
            if (safe == nullptr) return;
            const auto* id = ShiftyProcessor::engineLockId;
            if (result == 1) safe->plugin.setParameterLocked(id, !safe->plugin.isParameterLocked(id));
            else if (result == 2) safe->showLocksMenu();
            safe->repaint();
        });
}

void ShiftyEditor::showLocksMenu() {
    // Two columns, grouped like the device, so every lock is one click away and the menu fits above LOCKS.
    juce::PopupMenu menu;
    menu.setLookAndFeel(menuLook.get());
    auto ids = ShiftyProcessor::randomizableParameterIds();
    ids.insert(0, ShiftyProcessor::engineLockId);
    const auto add = [&](const char* id) {
        const int index = ids.indexOf(id);
        if (index < 0) return;
        if (ids[index] == ShiftyProcessor::engineLockId)
            menu.addItem(index + 1, "Engine (TALK / MOUTH / CLASSIC)", true, plugin.isParameterLocked(ids[index]));
        else if (auto* parameter = plugin.parameters().getParameter(ids[index]))
            menu.addItem(index + 1, parameter->getName(80), true, plugin.isParameterLocked(ids[index]));
    };
    const auto group = [&](const char* title, std::initializer_list<const char*> members) {
        menu.addSectionHeader(title);
        for (const auto* id : members) add(id);
    };
    group("Sound", { ShiftyProcessor::engineLockId, "shift", "focus", "bite", "drive", "mix", "output", "bypass", "subSafe", "subCut" });
    group("Drive and Smash", { "driveModel", "smash", "smashTime", "smashBalance" });
    group("Voice", { "vowelMorph", "voiceSet", "character", "talk", "vowel" });
    menu.addColumnBreak();
    group("Motion", { "motionEnable", "motionShape", "motionRate", "motionDepth", "motionSync", "motionFreeHz", "motionTarget" });
    group("Envelope and YOI", { "envAmount", "envAttack", "envRelease", "yoiAmount", "yoiFrom", "yoiTo", "yoiTime", "yoiShift" });
    menu.addSeparator();
    menu.addItem(1001, "Lock all");
    menu.addItem(1002, "Unlock all");
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(locksButton.get())
                          .withMinimumWidth(260),
        [keepLook = menuLook, safe = juce::Component::SafePointer<ShiftyEditor>(this), ids](int result) {
            if (safe == nullptr) return;
            if (result > 0 && result <= ids.size()) {
                const auto& id = ids[result - 1];
                safe->plugin.setParameterLocked(id, !safe->plugin.isParameterLocked(id));
            } else if (result == 1001 || result == 1002) {
                for (const auto& id : ids) safe->plugin.setParameterLocked(id, result == 1001);
            }
            safe->updateValueLabels();
            safe->repaint();
        });
}

void ShiftyEditor::mouseDown(const juce::MouseEvent& e) {
    idlePolicy.userInput(vfd::ui::monotonicMs());
    const auto p = designPoint(e.position);
    if (savingPreset) { if (saveFolderPickBounds.contains(p)) showSaveFolderMenu(); return; }
    // Right click on the engine selector: its randomization lock. Anywhere
    // else on the shell a control does not claim: editor size.
    if (e.mods.isPopupMenu()) {
        if (page == Page::sound && engineSelectorBounds.contains(p)) showEngineLockMenu();
        else if (page == Page::drive && driveModelBounds.contains(p)) showParameterLockMenu("driveModel", this);
        else showSizeMenu();
        return;
    }
    if (p.y >= 115.0f && p.y <= 161.0f && p.x >= pageTabs[0].getX() && p.x < pageTabs[pageCount - 1].getRight()) {
        for (int i = 0; i < pageCount; ++i)
            if (pageTabs[i].contains(p.x, juce::jlimit(pageTabs[i].getY(), pageTabs[i].getBottom() - 1.0f, p.y)))
                page = static_cast<Page>(i);
        updatePage();
        repaint();
        return;
    }
    const auto engine = plugin.engineMode();
    if (page == Page::sound) {
        // (The star beside the preset name is favoriteButton.)
        if (engineSelectorBounds.contains(p)) {
            if (engine == EngineMode::original) {
                plugin.useLatestSound();
            } else {
                const int segment = juce::jlimit(0, 2, static_cast<int>((p.x - engineSelectorBounds.getX()) / (engineSelectorBounds.getWidth() / 3.0f)));
                plugin.setEngine(segment == 0 ? EngineMode::talk : segment == 1 ? EngineMode::mouth : EngineMode::classic,
                                 plugin.classicLowLatency());
            }
            updatePage();
            repaint();
            return;
        }
    }
    if (page == Page::voice) {
        const auto voiceArea = engine == EngineMode::mouth ? mouthVoiceSetBounds : voiceSetBounds;
        if ((engine == EngineMode::talk || engine == EngineMode::mouth) && voiceArea.contains(p)) {
            setParameter("voiceSet", static_cast<float>(juce::jlimit(0, 2, static_cast<int>((p.x - voiceArea.getX()) / (voiceArea.getWidth() / 3.0f)))));
            repaint();
            return;
        }
        if (engine == EngineMode::classic && lowLatencyBounds.contains(p)) {
            plugin.setEngine(EngineMode::classic, !plugin.classicLowLatency());
            repaint();
            return;
        }
    }
    if (page == Page::drive && driveModelBounds.contains(p)) {
        if (engine == EngineMode::original) return;
        setParameter("driveModel", static_cast<float>(juce::jlimit(0, shifty::driveModelCount - 1,
            static_cast<int>((p.x - driveModelBounds.getX()) / (driveModelBounds.getWidth() / static_cast<float>(shifty::driveModelCount))))));
        repaint();
        return;
    }
    if (page == Page::motion) {
        if (motionTabBounds.contains(p)) {
            motionTab = static_cast<MotionTab>(juce::jlimit(0, 2, static_cast<int>((p.x - motionTabBounds.getX()) / (motionTabBounds.getWidth() / 3.0f))));
            updatePage();
            repaint();
            return;
        }
        if (motionTab == MotionTab::lfo) {
            if (lfoCells[0].contains(p)) showShapeMenu();
            else if (lfoCells[1].contains(p) && isOn("motionSync")) showRateMenu();
            else if (lfoCells[4].contains(p) && engine == EngineMode::talk) showTargetMenu();
            return;
        }
        if (motionTab == MotionTab::yoi && engine != EngineMode::original) {
            if (yoiCells[1].contains(p)) showVowelMenu("yoiFrom");
            else if (yoiCells[2].contains(p)) showVowelMenu("yoiTo");
            return;
        }
    }
    if (page == Page::presets) {
        if (savingPreset) {
            if (saveFolderPickBounds.contains(p)) showSaveFolderMenu();
            return;
        }
        if (folderChipBounds.contains(p)) {
            showFolderMenu();
        } else if (presetFilterBounds[0].contains(p) || presetFilterBounds[1].contains(p)
                   || presetFilterBounds[2].contains(p)) {
            presetFilter = presetFilterBounds[0].contains(p) ? PresetFilter::factory :
                           presetFilterBounds[1].contains(p) ? PresetFilter::user : PresetFilter::favorites;
            presetFolderFilter = {};
            refreshPresetList();
            repaint();
        } else if (p.y >= presetListTop && p.y < presetListBottom && p.x >= 183.0f && p.x < 933.0f) {
            const int index = firstPreset + static_cast<int>((p.y - presetListTop) / presetRowHeight);
            if (index >= 0 && index < static_cast<int>(presetItems.size())) {
                if (p.x >= 895.0f) {
                    // The star column toggles a favorite.
                    const auto& item = presetItems[static_cast<size_t>(index)];
                    toggleFavorite(item.folder, item.name);
                    updateFavoriteButton();
                }
                selectedPreset = index;
                repaint();
            }
        } else if (p.y >= 443.0f && p.y < 479.0f && p.x >= 792.0f && p.x < 932.0f) {
            beginPresetSave();
        }
    }
}

void ShiftyEditor::mouseDoubleClick(const juce::MouseEvent& e) {
    if (page != Page::presets || savingPreset) return;
    const auto p = designPoint(e.position);
    if (p.y >= presetListTop && p.y < presetListBottom && p.x >= 183.0f && p.x < 895.0f) {
        const int index = firstPreset + static_cast<int>((p.y - presetListTop) / presetRowHeight);
        if (index >= 0 && index < static_cast<int>(presetItems.size())) {
            selectedPreset = index;
            loadSelectedPreset();
        }
    }
}

void ShiftyEditor::mouseWheelMove(const juce::MouseEvent& e,
                                   const juce::MouseWheelDetails& wheel) {
    const auto p = designPoint(e.position);
    if (page == Page::presets && !savingPreset && p.y >= presetListTop && p.y <= presetListBottom) {
        // Scroll by the wheel's own distance. Sideways swipes leave the list alone. A trackpad (smooth
        // deltas, momentum included) moves the rows with the fingers: JUCE's macOS deltas are 0.5 / 256 per
        // pixel. A wheel notch moves at least one row, more for a fast spin (14 rows per unit, as JUCE's
        // own lists: three on Windows and Linux).
        if (wheel.deltaY == 0.0f || std::abs(wheel.deltaX)>=std::abs(wheel.deltaY)) return;
        const float rowPixels = juce::jmax(1.0f, 42.0f * static_cast<float>(getHeight()) / editorHeight);
        const float rows = wheel.isSmooth ? -wheel.deltaY * 512.0f / rowPixels
                                          : (wheel.deltaY < 0.0f ? 1.0f : -1.0f)
                                                * juce::jmax(1.0f, std::round(std::abs(wheel.deltaY) * 14.0f));
        if (!wheel.isSmooth || (rows > 0.0f) != (wheelRows > 0.0f)) wheelRows = 0.0f;
        wheelRows += rows;
        const int maxFirst = std::max(0, static_cast<int>(presetItems.size()) - 4);
        const int whole = static_cast<int>(wheelRows); // toward zero; the rest waits for more travel
        firstPreset = juce::jlimit(0, maxFirst, firstPreset + whole);
        wheelRows -= static_cast<float>(whole);
        // Travel stored up against an end would delay the way back.
        if ((firstPreset == 0 && wheelRows < 0.0f) || (firstPreset == maxFirst && wheelRows > 0.0f)) wheelRows = 0.0f;
        repaint();
    } else {
        juce::AudioProcessorEditor::mouseWheelMove(e, wheel);
    }
}

bool ShiftyEditor::keyPressed(const juce::KeyPress& key) {
    // The preset arrows are handled by hostKeys. Escape closes the save panel when it is open but its
    // fields have let go of the keyboard; every other key (space, Return, Tab, letters, Cmd-Z and the other
    // shortcuts) belongs to the host. The on-screen UNDO and REDO keys undo SHIFTY's own changes.
    if (savingPreset && key == juce::KeyPress::escapeKey) {
        savingPreset = false;
        updatePage();
        repaint();
        return true;
    }
    return false;
}

} // namespace shifty
