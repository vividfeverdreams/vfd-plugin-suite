#include "BackScratchEditor.h"
#include "ScratchPattern.h"
#include "PatternEditing.h"
#include "PhraseBuilder.h"
#include "PresetBank.h"
#include "BinaryData.h"
#include "VfdInfo.h"
#include "TypeRestoreStyle.h"
#include "TypeRestoreSave.h"
#include "TypeRestoreTooltip.h"
#include "AuditPresetFiles.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <set>

namespace backScratch {

namespace {
// Play Every in the phrase's own units: "EVERY 2ND BAR", "EVERY 4TH BEAT", or for a phrase longer than one bar
// or beat "LAST 2 OF EVERY 8 BARS". durationChoice: 0 = 1/2 beat, 1 = 1 beat, 2 = 2 beats, 3 = 1 bar ... 7 = 16 bars.
juce::String playEveryText(int every, int durationChoice)
{
    const char* ordinal = every == 2 ? "2ND" : every == 4 ? "4TH" : "8TH";
    const int choice = std::clamp(durationChoice, 0, 7);
    if (choice == 0) return juce::String("EVERY ") + ordinal + " HALF BEAT";
    if (choice == 1) return juce::String("EVERY ") + ordinal + " BEAT";
    if (choice == 3) return juce::String("EVERY ") + ordinal + " BAR";
    const int length = choice == 2 ? 2 : 1 << (choice - 3); // beats for choice 2, bars from choice 4
    return "LAST " + juce::String(length) + " OF EVERY " + juce::String(length * every) + (choice == 2 ? " BEATS" : " BARS");
}

// The user browser: folders below the user preset root that hold .backscratch
// files, in name order, then loose files as "Unfiled". Only reads the disk; the
// root is created when something is saved.
std::vector<std::pair<juce::String, std::vector<juce::File>>> userPresetFolders()
{
    const auto byName = [](const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural(b.getFileName()) < 0; };
    const auto root = BackScratchProcessor::userPresetRoot();
    std::vector<std::pair<juce::String, std::vector<juce::File>>> result;
    const auto addFolder = [&](const juce::File& folder, const juce::String& name) {
        auto presets = folder.findChildFiles(juce::File::findFiles, false, "*.backscratch");
        std::sort(presets.begin(), presets.end(), byName);
        if (!presets.isEmpty()) result.emplace_back(name, std::vector<juce::File>(presets.begin(), presets.end()));
    };
    std::set<std::filesystem::path> visited;
    std::function<void(const juce::File&)> visit = [&](const juce::File& folder) {
        std::error_code error;
        const auto canonical = std::filesystem::weakly_canonical(vfd::ui::detail::toFilesystemPath(folder), error);
        if (error || !visited.insert(canonical).second) return;
        auto folders = folder.findChildFiles(juce::File::findDirectories, false);
        std::sort(folders.begin(), folders.end(), byName);
        for (const auto& child : folders) {
            const auto relative = child.getRelativePathFrom(root);
            if (!auditUi::validUserFolder(root, relative)) continue;
            addFolder(child, relative);
            visit(child);
        }
    };
    visit(root);
    if (root.isDirectory()) addFolder(root, "Unfiled");
    return result;
}

constexpr float canvasWidth = 1122.0f, canvasHeight = 1402.0f;
// Default editor size: the enclosure fills the window edge to edge (design viewport 972 x 1308 at 1/1.3886).
constexpr int editorWidth = 700, editorHeight = 942, minimumEditorWidth = 420, maximumEditorWidth = 1050;
const auto cream = juce::Colour::fromRGB(246, 232, 215);
const auto cyan = juce::Colour::fromRGB(179, 237, 242);
const auto deep = juce::Colour::fromRGB(22, 10, 13);
const auto burgundy = juce::Colour::fromRGB(76, 12, 22);
const auto red = juce::Colour::fromRGB(226, 41, 62);
const auto lime = juce::Colour(0xffd7f76c);
const auto midnight = juce::Colour(0xff071343);
juce::Rectangle<float> rectangle(float x, float y, float w, float h) { return {x, y, w, h}; }
void drawLock(juce::Graphics& g, juce::Point<float> centre, bool locked)
{
    juce::Path shackle;
    shackle.startNewSubPath(centre.x - 7, centre.y);
    shackle.lineTo(centre.x - 7, centre.y - 7);
    if (locked) {
        shackle.cubicTo(centre.x - 7, centre.y - 17, centre.x + 7, centre.y - 17,
                       centre.x + 7, centre.y - 7);
        shackle.lineTo(centre.x + 7, centre.y);
    } else {
        shackle.cubicTo(centre.x - 7, centre.y - 18, centre.x + 8, centre.y - 18,
                       centre.x + 8, centre.y - 8);
    }
    g.strokePath(shackle, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));
    g.fillRoundedRectangle(rectangle(centre.x - 11, centre.y - 1, 22, 17), 4.0f);
}
juce::Rectangle<float> keyArtBounds(BackScratchEditor::Control control)
{
    using C = BackScratchEditor::Control;
    // Expand hits without stretching the existing soft-key art.
    switch (control) {
        case C::shiftLeft: return rectangle(520, 520, 34, 28);
        case C::shiftRight: return rectangle(570, 520, 34, 28);
        case C::pagePattern: return rectangle(620, 522, 130, 24);
        case C::pagePerform: return rectangle(760, 522, 132, 24);
        case C::pencil: return rectangle(476, 195, 112, 38);
        case C::drawOptions: return rectangle(588, 195, 26, 38);
        case C::load: return rectangle(596, 99, 293, 37);
        case C::slotA: case C::slotB: case C::slotC: case C::slotD:
        case C::slotE: case C::slotF: case C::slotG: case C::slotH:
            return rectangle(236.0f + (int(control)-int(C::slotA))*38, 438, 34, 52);
        default: return BackScratchEditor::controlBounds(control);
    }
}

int initialEditorWidth()
{
    // Keep the whole device on screen on 13-14" laptops: leave room for the host's window chrome.
    if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) {
        const int available = display->userArea.getHeight() - 110;
        if (available < editorHeight)
            return juce::jmax(minimumEditorWidth, editorWidth * available / editorHeight);
    }
    return editorWidth;
}

// Shared visual language with YOI-BOI: rounded lime die, five dark pips,
// a cream physical cap and the same italic Chakra Petch label.
// Menu previews are rendered from the same scratch trajectory as the main
// screen, so the little contour is a useful starting point, not decoration.
class EditMenuRow final : public juce::PopupMenu::CustomComponent {
public:
    EditMenuRow(juce::String titleIn, juce::String detailIn, int modeIn,
                std::optional<ScratchPattern> shapeIn, bool selectedIn, juce::Typeface::Ptr faceIn)
        : title(std::move(titleIn)), detail(std::move(detailIn)), shape(std::move(shapeIn)),
          face(std::move(faceIn)), mode(modeIn), selected(selectedIn)
    {
        setName(title);
    }
    void getIdealSize(int& width, int& height) override { width = 390; height = detail.isEmpty() ? 42 : 53; }
    void paint(juce::Graphics& g) override {
        const auto box = getLocalBounds().toFloat();
        if (isItemHighlighted()) {
            g.setColour(burgundy.brighter(0.25f));
            g.fillRoundedRectangle(box.reduced(3, 1), 5.0f);
        }
        const auto chart = juce::Rectangle<float>(12, box.getCentreY() - 12, 72, 24);
        g.setColour(cyan.withAlpha(0.13f));
        g.drawRoundedRectangle(chart.expanded(3, 4), 3.0f, 1.0f);
        juce::Path contour;
        if (shape) {
            const double range = patternEditingDelayRange(*shape);
            for (int i = 0; i <= 96; ++i) {
                const double phase = std::min(1.0 - 1.0e-9, i / 96.0);
                const auto value = evaluatePattern(*shape, phase * shape->beats);
                const auto point = juce::Point<float>(chart.getX() + static_cast<float>(phase) * chart.getWidth(),
                    chart.getBottom() - static_cast<float>(value.delayBeats / range) * chart.getHeight());
                if (i == 0) contour.startNewSubPath(point); else contour.lineTo(point);
            }
        } else {
            contour.startNewSubPath(chart.getX(), chart.getBottom() - 3);
            if (mode == 0) {
                contour.cubicTo(chart.getX() + 9, chart.getBottom() - 3, chart.getX() + 10, chart.getY(), chart.getX() + 23, chart.getY() + 2);
                contour.cubicTo(chart.getX() + 38, chart.getY() + 3, chart.getX() + 40, chart.getBottom(), chart.getX() + 49, chart.getBottom() - 3);
                contour.cubicTo(chart.getX() + 60, chart.getBottom() - 5, chart.getX() + 62, chart.getY() + 3, chart.getRight(), chart.getY() + 4);
            } else if (mode == 1) contour.lineTo(chart.getRight(), chart.getY() + 3);
            else contour.cubicTo(chart.getCentreX(), chart.getBottom() - 3, chart.getCentreX(), chart.getY() + 3, chart.getRight(), chart.getY() + 3);
        }
        g.setColour(cyan);
        g.strokePath(contour, juce::PathStrokeType(1.65f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setFont(juce::Font(juce::FontOptions(face).withHeight(15)));
        g.setColour(isItemHighlighted() ? cyan : cream);
        g.drawText(title, juce::Rectangle<int>(99, detail.isEmpty() ? 8 : 6, getWidth() - 120, 25), juce::Justification::centredLeft, true);
        if (detail.isNotEmpty()) {
            g.setFont(juce::Font(juce::FontOptions(face).withHeight(11.5f)));
            g.setColour(cream.withAlpha(0.58f));
            g.drawText(detail, juce::Rectangle<int>(99, 28, getWidth() - 108, 17), juce::Justification::centredLeft, true);
        }
        if (selected) {
            g.setColour(cyan);
            g.fillEllipse(static_cast<float>(getWidth() - 15), box.getCentreY() - 2.5f, 5, 5);
        }
    }
private:
    juce::String title, detail;
    std::optional<ScratchPattern> shape;
    juce::Typeface::Ptr face;
    int mode;
    bool selected;
};

class DurationKnobLookAndFeel final : public typeRestore::TooltipLookAndFeel {
public:
    explicit DurationKnobLookAndFeel(juce::Typeface::Ptr typeface)
        : TooltipLookAndFeel(deep, cyan, typeface), menuFace(std::move(typeface)) {
        setColour(juce::PopupMenu::textColourId, cream);
        setColour(juce::PopupMenu::headerTextColourId, cyan);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, burgundy.brighter(0.35f));
        setColour(juce::PopupMenu::highlightedTextColourId, cyan);
        setColour(juce::TooltipWindow::textColourId, cream);
        setColour(juce::TooltipWindow::outlineColourId, cream.withAlpha(0.35f));
    }
    juce::Font getPopupMenuFont() override { return juce::Font(juce::FontOptions(menuFace).withHeight(16)); }
    juce::Typeface::Ptr menuFace;
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float position, float startAngle, float endAngle, juce::Slider& slider) override
    {
        // The sculpted cap is photographed in the panel. Only live markings sit
        // on top, as in the other two devices in this family.
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width), static_cast<float>(height));
        const auto centre = bounds.getCentre();
        const float radius = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto pointAt = [centre](float angle, float distance) {
            return centre + juce::Point<float>(std::sin(angle) * distance, -std::cos(angle) * distance);
        };
        for (int tick = 0; tick < BackScratchProcessor::phraseDurationCount; ++tick) {
            const float angle = startAngle + (endAngle - startAngle) * tick
                                                 / (BackScratchProcessor::phraseDurationCount - 1);
            g.setColour(tick <= juce::roundToInt(position * (BackScratchProcessor::phraseDurationCount - 1))
                            ? cream : burgundy.withAlpha(0.45f));
            g.drawLine({pointAt(angle, radius * 0.915f), pointAt(angle, radius * 0.975f)}, 2.2f);
        }
        const float angle = startAngle + position * (endAngle - startAngle);
        const auto tip = pointAt(angle, radius * 0.63f);
        const auto tail = pointAt(angle, radius * 0.33f);
        g.setColour(burgundy.darker(0.25f));
        g.drawLine({tail, tip}, radius * 0.068f);
        g.fillEllipse(tip.x - radius * 0.034f, tip.y - radius * 0.034f,
                      radius * 0.068f, radius * 0.068f);
        if (slider.isMouseOverOrDragging()) {
            g.setColour(cream.withAlpha(0.5f));
            g.drawEllipse(bounds.reduced(radius * 0.15f), 1.3f);
        }
    }
};
}

BackScratchEditor::BackScratchEditor(BackScratchProcessor& owner)
    : AudioProcessorEditor(owner), scratchProcessor(owner)
{
    shell = juce::ImageFileFormat::loadFrom(BinaryData::Interiorv8_png, BinaryData::Interiorv8_pngSize);
    originalShell = juce::ImageFileFormat::loadFrom(BinaryData::Shell_png, BinaryData::Shell_pngSize);
    regularTypeface = juce::Typeface::createSystemTypefaceFor(BinaryData::ChakraPetchSemiBold_ttf,
                                                              BinaryData::ChakraPetchSemiBold_ttfSize);
    italicTypeface = juce::Typeface::createSystemTypefaceFor(BinaryData::ChakraPetchBoldItalic_ttf,
                                                             BinaryData::ChakraPetchBoldItalic_ttfSize);
    knobLookAndFeel = std::make_unique<DurationKnobLookAndFeel>(regularTypeface);
    tooltipWindow = std::make_unique<vfd::ui::Tooltips>(*static_cast<DurationKnobLookAndFeel*>(knobLookAndFeel.get()));
    setLookAndFeel(knobLookAndFeel.get());
    durationKnob.setLookAndFeel(knobLookAndFeel.get());
    durationKnob.setName("Phrase length");
    durationKnob.setComponentID("phrase-duration");
    durationKnob.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    durationKnob.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                                     juce::MathConstants<float>::pi * 2.75f, true);
    durationKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    durationKnob.setRange(0, BackScratchProcessor::phraseDurationCount - 1, 1);
    vfd::ui::configureSlider(durationKnob);
    durationKnob.setDoubleClickReturnValue(true, 3.0);
    durationKnob.setWantsKeyboardFocus(false);
    durationKnob.setMouseClickGrabsKeyboardFocus(false);
    durationKnob.setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    durationKnob.setTooltip("Drag up or down to change length. Shift-drag for fine control. Double-click for 1 bar.");
    durationKnob.onContext = [this] { choosePhraseLock(); };
    durationKnob.onValueChange = [this] { statusLine.clear(); repaint(); };
    addAndMakeVisible(durationKnob);
    durationAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        owner.parameters(), "phraseDuration", durationKnob);
    const auto infoTheme = vfd::themeFor("BACK-SCRATCH");
    infoButton = std::make_unique<vfd::InfoButton>(infoTheme, regularTypeface);
    infoButton->setName("INFO");
    infoButton->paintKey = [this, infoTheme](juce::Graphics& g, juce::Rectangle<float> bounds, bool over, bool down) {
        juce::Graphics::ScopedSaveState state(g);
        // A recessed socket, a dark travel gap, and a raised resin cap make the
        // control read as part of the hardware even before hover feedback.
        const auto scale = juce::jmin(bounds.getWidth() / 96.0f, bounds.getHeight() / 38.0f);
        g.addTransform(juce::AffineTransform::scale(scale).translated(
            (bounds.getWidth() - 96.0f * scale) * 0.5f, (bounds.getHeight() - 38.0f * scale) * 0.5f));
        const juce::Rectangle<float> socket(1, 1, 94, 36);
        g.setColour(juce::Colours::black.withAlpha(0.44f));
        g.fillRoundedRectangle(socket.translated(0, 1), 11);
        g.setGradientFill(juce::ColourGradient(infoTheme.socket.darker(0.5f), 0, 1,
                                              infoTheme.socket.brighter(0.32f), 0, 37, false));
        g.fillRoundedRectangle(socket, 10);
        g.setColour(infoTheme.accent.withAlpha(0.25f));
        g.drawRoundedRectangle(socket.reduced(0.5f), 10, 0.8f);
        g.setColour(juce::Colours::black.withAlpha(0.73f));
        g.fillRoundedRectangle({ 5, 4, 86, 29 }, 8);
        auto cap = juce::Rectangle<float>(7, down ? 7.0f : 5.0f, 82, 26);
        if (!down) {
            g.setColour(infoTheme.keyBottom.darker(0.7f));
            g.fillRoundedRectangle(cap.translated(0, 3), 7);
        }
        const auto top = over ? infoTheme.keyTop.brighter(0.12f) : infoTheme.keyTop;
        g.setGradientFill(juce::ColourGradient(top, 0, cap.getY(), infoTheme.keyBottom,
                                              0, cap.getBottom(), false));
        g.fillRoundedRectangle(cap, 7);
        g.setColour(juce::Colours::white.withAlpha(down ? 0.30f : 0.75f));
        g.drawRoundedRectangle(cap.reduced(0.65f), 6.2f, 0.8f);
        g.setColour(infoTheme.accent.withAlpha(0.24f));
        g.drawHorizontalLine(static_cast<int>(cap.getBottom() - 2), 15, 81);
        g.setFont(vfd::font(regularTypeface, 12.5f).withExtraKerningFactor(0.16f));
        g.setColour(infoTheme.keyInk);
        g.drawText("INFO", cap.translated(0, -0.3f), juce::Justification::centred, false);
    };
    infoOverlay = std::make_unique<vfd::InfoOverlay>("BACK-SCRATCH", infoTheme,
        BinaryData::VfdLogo_svg, BinaryData::VfdLogo_svgSize, regularTypeface);
    infoButton->onClick = [this] { infoOverlay->open(infoButton.get()); };
    addAndMakeVisible(*infoButton);
    addChildComponent(*infoOverlay);
    setOpaque(true);
    setResizable(true, false);
    setResizeLimits(minimumEditorWidth, minimumEditorWidth * editorHeight / editorWidth,
                    maximumEditorWidth, maximumEditorWidth * editorHeight / editorWidth);
    if (auto* constrainer = getConstrainer()) constrainer->setFixedAspectRatio(double(editorWidth) / editorHeight);
    int width = initialEditorWidth();
    // Reopen the exact saved size; only a manual SIZE choice changes it.
    if (const float saved = owner.editorScale(); saved > 0.0f)
        width = juce::roundToInt(editorWidth * saved);
    setSize(width, juce::roundToInt(width * double(editorHeight) / editorWidth));
    setTitle(juce::String::fromUTF8("BACK-SCRATCH — live scratch variations"));
    for (int channel = 0; channel < 2; ++channel) {
        scratchProcessor.consumeOutputPeak(channel); // discard history from before this window opened
        meterLevels[size_t(channel)] = scratchProcessor.outputPeak(channel);
    }
    startTimerHz(30);
    // No child takes the keyboard (the knob, INFO key and tooltip); the INFO
    // page and open menus are allowed to while they are showing.
    hostKeys.apply();
}

std::unique_ptr<juce::ComponentTraverser> BackScratchEditor::createKeyboardFocusTraverser()
{
    return vfd::HostKeys::createTraverser();
}

BackScratchEditor::~BackScratchEditor()
{
    stopTimer();
    closeEditMenu();
    if (saveWindow) saveWindow->exitModalState(0);
    tooltipWindow.reset();
    finishGridGesture(false);
    if (draggingBar != Control::none)
        if (const auto bar = barFor(draggingBar))
            if (auto* parameter = scratchProcessor.parameters().getParameter(bar->id)) parameter->endChangeGesture();
    durationKnob.finishDrag();
    durationAttachment.reset();
    durationKnob.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

juce::Rectangle<float> BackScratchEditor::controlBounds(Control control) noexcept
{
    switch (control) {
        case Control::randomize: return rectangle(619, 723, 264, 154);
        case Control::keepSub:   return rectangle(221, 1034, 326, 129);
        case Control::phraseDuration: return rectangle(253, 643, 310, 310);
        case Control::phraseLock: return rectangle(569, 651, 44, 44);
        case Control::dotted:   return rectangle(633, 651, 117, 44);
        case Control::triplet:  return rectangle(765, 651, 119, 44);
        case Control::shiftLeft: return rectangle(518, 515, 38, 38);
        case Control::shiftRight: return rectangle(568, 515, 38, 38);
        // Keep the audit actions beside the original hero name, with 9-unit gaps.
        case Control::randomPreset: return rectangle(654, 251, 47, 47);
        case Control::previous: return rectangle(710, 251, 47, 47);
        case Control::next:     return rectangle(766, 251, 47, 47);
        case Control::presets:  return rectangle(229, 236, 416, 68);
        case Control::save:     return rectangle(822, 251, 73, 47);
        case Control::load:     return rectangle(596, 99, 293, 38);
        case Control::pencil:   return rectangle(476, 195, 100, 38);
        case Control::drawOptions: return rectangle(576, 195, 38, 38);
        case Control::shapes:   return rectangle(622, 195, 106, 38);
        case Control::eraser:   return rectangle(736, 195, 42, 38);
        case Control::undo:     return rectangle(804, 195, 42, 38);
        case Control::redo:     return rectangle(852, 195, 42, 38);
        // Screen soft keys below the display, where the 0.10 "01 / 75" counter sat.
        case Control::pagePattern: return rectangle(618, 515, 134, 38);
        case Control::pagePerform: return rectangle(758, 515, 136, 38);
        // PERFORM page, inside the graph area (230, 314, 664, 180).
        case Control::engage:   return rectangle(236, 318, 150, 52);
        case Control::quantize: return rectangle(394, 318, 118, 52);
        case Control::retrigger: return rectangle(520, 318, 116, 52);
        case Control::every:    return rectangle(644, 318, 118, 52);
        case Control::lookback: return rectangle(770, 318, 118, 52);
        case Control::mix:      return rectangle(236, 378, 212, 52);
        case Control::depth:    return rectangle(456, 378, 212, 52);
        case Control::output:   return rectangle(676, 378, 212, 52);
        case Control::slotA: case Control::slotB: case Control::slotC: case Control::slotD:
        case Control::slotE: case Control::slotF: case Control::slotG: case Control::slotH: {
            const int slot = static_cast<int>(control) - static_cast<int>(Control::slotA);
            return rectangle(234.0f + slot * 38.0f, 438, 38, 52);
        }
        case Control::chain:    return rectangle(546, 438, 108, 52);
        case Control::split:    return rectangle(662, 438, 110, 52);
        case Control::history:  return rectangle(780, 438, 108, 52);
        case Control::none:     break;
    }
    return {};
}

bool BackScratchEditor::isControlVisible(Control control) const noexcept
{
    // Drawing tools belong to the PATTERN page; the performance controls sit
    // in the same screen area on the PERFORM page.
    const auto drawing = {Control::pencil, Control::drawOptions, Control::shapes, Control::eraser, Control::undo, Control::redo};
    if (std::find(drawing.begin(), drawing.end(), control) != drawing.end()) return !performPage;
    if (control >= Control::engage && control <= Control::history) return performPage;
    return true;
}

bool BackScratchEditor::sizeFits(float scale, juce::Rectangle<float> userArea) noexcept
{
    return vfd::ui::sizeFits({editorWidth, editorHeight}, scale, userArea.toNearestInt());
}

void BackScratchEditor::applyScale(float scale)
{
    setSize(juce::roundToInt(editorWidth * scale), juce::roundToInt(editorHeight * scale));
    scratchProcessor.setEditorScale(scale);
}

void BackScratchEditor::showSizeMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader("SIZE");
    const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
    const float current = static_cast<float>(getWidth()) / editorWidth;
    const auto workArea = display ? display->userArea : getScreenBounds();
    vfd::ui::addSizeMenuItems(menu, {editorWidth, editorHeight}, workArea, juce::roundToInt(current * 100));
    const auto safe = juce::Component::SafePointer<BackScratchEditor>(this);
    showEditMenu(menu, Control::none, [safe, workArea](int result) {
        if (!safe) return;
        const int percent = result == 1000 ? vfd::ui::largestFittingSize({editorWidth, editorHeight}, workArea) : result;
        if (percent == 90 || percent == 100 || percent == 125 || percent == 150) safe->applyScale(percent / 100.0f);
    });
}

void BackScratchEditor::showSlotMenu(int slot)
{
    slot = std::clamp(slot, 0, BackScratchProcessor::slotCount - 1);
    const auto letter = juce::String::charToString(static_cast<juce::juce_wchar>('A' + slot));
    const int selected = scratchProcessor.selectedSlot();
    const auto selectedLetter = juce::String::charToString(static_cast<juce::juce_wchar>('A' + selected));
    juce::PopupMenu menu;
    menu.addSectionHeader("SLOT " + letter);
    menu.addItem(1, "Select slot " + letter, true, selected == slot);
    menu.addItem(2, "Copy slot " + selectedLetter + " here", selected != slot);
    if (slot != 0) menu.addItem(3, "Copy slot A here", selected != 0);
    if (slot != 0) menu.addItem(4, "Clear slot " + letter, scratchProcessor.slotFilled(slot));
    const auto safe = juce::Component::SafePointer<BackScratchEditor>(this);
    showEditMenu(menu, static_cast<Control>(static_cast<int>(Control::slotA) + slot), [safe, slot, selected](int result) {
        if (safe == nullptr) return;
        auto& processor = safe->scratchProcessor;
        if (result == 1) processor.selectSlot(slot);
        else if (result == 2) processor.copyPatternToSlot(selected, slot);
        else if (result == 3) processor.copyPatternToSlot(0, slot);
        else if (result == 4) processor.clearSlot(slot);
        safe->repaint();
    });
}

juce::Rectangle<float> BackScratchEditor::patternBounds() noexcept
{
    return rectangle(230, 314, 664, 180);
}

bool BackScratchEditor::patternHitTest(juce::Point<float> point) noexcept
{
    const auto bounds = patternBounds();
    // Both the baseline and the final grid boundary are drawing surfaces.
    // Allow only floating-point round-trip error from editor scaling; this
    // must not extend the editing area into the labels or nearby controls.
    constexpr float edgeTolerance = 0.001f;
    return point.x >= bounds.getX() - edgeTolerance && point.x <= bounds.getRight() + edgeTolerance
        && point.y >= bounds.getY() - edgeTolerance && point.y <= bounds.getBottom() + edgeTolerance;
}

juce::Rectangle<float> BackScratchEditor::designViewport() noexcept
{
    // Hug the enclosure's straight edges so it meets the window on every side; the artwork's corners
    // were tightened (Assets/Interior-v8.png, shared/tools/tighten_shell_corners.py) to match.
    return rectangle(73, 49, 972, 1308);
}

juce::AffineTransform BackScratchEditor::designToEditor() const noexcept
{
    const auto view = designViewport();
    return juce::AffineTransform::translation(-view.getX(), -view.getY())
        .scaled(static_cast<float>(getWidth()) / view.getWidth(),
                static_cast<float>(getHeight()) / view.getHeight());
}

void BackScratchEditor::resized()
{
    static_cast<DurationKnobLookAndFeel*>(knobLookAndFeel.get())->setTooltipScale(
        static_cast<float>(getWidth()) / editorWidth);
    // A visible native tooltip retains its old bounds until the hover changes.
    // Dismiss it so the next tip measures and paints at the same new scale.
    if (tooltipWindow) tooltipWindow->hideTip();
    durationKnob.setBounds(controlBounds(Control::phraseDuration).transformedBy(designToEditor()).toNearestInt());
    if (infoButton) infoButton->setBounds(typeRestore::infoKey().transformedBy(designToEditor()).toNearestInt());
    if (infoOverlay) infoOverlay->setEditorBounds(getLocalBounds(), {editorWidth, editorHeight});
    if (saveWindow)
        if (auto* panel = dynamic_cast<typeRestore::PresetSavePanel*>(saveWindow->getContentComponent()))
            panel->setEditorScale(static_cast<float>(getWidth()) / editorWidth);
    enclosureCache = {};
}

juce::Point<float> BackScratchEditor::designPoint(juce::Point<float> point) const noexcept
{
    return point.transformedBy(designToEditor().inverted());
}

BackScratchEditor::Control BackScratchEditor::controlAt(juce::Point<float> p) const noexcept
{
    for (const auto control : { Control::randomize, Control::keepSub, Control::phraseLock,
                               Control::dotted, Control::triplet, Control::shiftLeft, Control::shiftRight,
                               Control::randomPreset, Control::previous, Control::next, Control::presets, Control::save, Control::load,
                               Control::pencil, Control::eraser, Control::undo, Control::redo, Control::drawOptions, Control::shapes,
                               Control::pagePattern, Control::pagePerform, Control::engage, Control::quantize,
                               Control::retrigger, Control::every, Control::lookback, Control::mix, Control::depth,
                               Control::output, Control::slotA, Control::slotB, Control::slotC, Control::slotD,
                               Control::slotE, Control::slotF, Control::slotG, Control::slotH,
                               Control::chain, Control::split, Control::history })
        if (isControlVisible(control) && controlBounds(control).contains(p)) return control;
    return Control::none;
}

std::optional<BackScratchEditor::Bar> BackScratchEditor::barFor(Control control) noexcept
{
    if (control == Control::mix) return Bar {"wetMix", 0.0f, 100.0f, 100.0f};
    if (control == Control::depth) return Bar {"depth", 0.0f, 200.0f, 100.0f};
    if (control == Control::output) return Bar {"outputTrim", -12.0f, 12.0f, 0.0f};
    return std::nullopt;
}

void BackScratchEditor::dragBar(Control control, juce::Point<float> point, bool shift)
{
    const auto bar = barFor(control);
    if (!bar) return;
    const float width = controlBounds(control).getWidth() - 24.0f;
    const float value = bar->low + float(barDrag.drag(point.x, shift, width)) * (bar->high - bar->low);
    if (auto* parameter = scratchProcessor.parameters().getParameter(bar->id))
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    repaint();
}

void BackScratchEditor::drawText(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> box,
                                float size, juce::Colour colour, juce::Justification align, bool italic) const
{
    g.setColour(colour);
    g.setFont(typeRestore::font(italic ? italicTypeface : regularTypeface, size));
    // Ellipsize long names without squeezing the approved letterforms.
    g.drawText(text, box, align, true);
}

void BackScratchEditor::drawNumber(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> box,
                                   float size, juce::Colour colour, juce::Justification align) const
{
    drawText(g, text, box, size, colour, align);
}

void BackScratchEditor::repaintDesign(juce::Rectangle<float> box)
{
    repaint(box.transformedBy(designToEditor()).getSmallestIntegerContainer());
}

void BackScratchEditor::showStatus(const juce::String& text, bool error)
{
    idlePolicy.userInput(vfd::ui::monotonicMs());
    statusLine = text;
    statusIsError = error;
    repaint();
}

juce::Rectangle<float> BackScratchEditor::statusBounds(bool perform, bool twoLines) noexcept
{
    // The small category/status eyebrow sits above the hero name, beside the tools.
    const float width = perform ? 664.0f : 232.0f;
    return twoLines ? rectangle(230, 195, width, 38) : rectangle(230, 207, width, 26);
}

juce::StringArray BackScratchEditor::statusLayout(const juce::Font& font, const juce::String& text, bool perform)
{
    const float width = statusBounds(perform, false).getWidth();
    const auto widthOf = [&font](const juce::String& line) { return juce::GlyphArrangement::getStringWidth(font, line); };
    if (widthOf(text) * statusMinimumScale <= width) return {text};
    // Two lines. Prefer a break just after a " / " separator, then any space;
    // among breaks whose lines both fit, take the best balanced. Never break
    // just before a "/", so a line may end with one but not start with it.
    int best = -1;
    float bestScore = std::numeric_limits<float>::max();
    for (int space = text.indexOfChar(' '); space > 0; space = text.indexOfChar(space + 1, ' ')) {
        if (text[space + 1] == '/') continue;
        const float widest = std::max(widthOf(text.substring(0, space).trimEnd()), widthOf(text.substring(space + 1).trimStart()));
        const bool fits = widest * statusMinimumScale <= width;
        const bool separator = text[space - 1] == '/';
        const float score = widest + (fits ? 0.0f : 1.0e6f) + (separator ? 0.0f : 1.0e3f);
        if (score < bestScore) { bestScore = score; best = space; }
    }
    if (best < 0) return {text};
    return {vfd::ui::fittedLabel(text.substring(0, best).trimEnd(), {}, font, width),
            vfd::ui::fittedLabel(text.substring(best + 1).trimStart(), {}, font, width)};
}

void BackScratchEditor::drawStatus(juce::Graphics& g, const juce::String& text, juce::Colour colour) const
{
    const juce::Font font(juce::FontOptions(regularTypeface).withHeight(statusFontHeight));
    const auto lines = statusLayout(font, text, performPage);
    g.setColour(colour);
    g.setFont(font);
    if (lines.size() == 1) {
        vfd::ui::drawLabel(g, text, {}, statusBounds(performPage, false), font, juce::Justification::centredLeft);
        return;
    }
    auto box = statusBounds(performPage, true).withSizeKeepingCentre(statusBounds(performPage, true).getWidth(), 32.0f);
    for (const auto& line : lines)
        vfd::ui::drawLabel(g, line, {}, box.removeFromTop(16), font, juce::Justification::centredLeft);
}

void BackScratchEditor::paintEnclosure(juce::Graphics& g)
{
    // Composite the shell once per size and screen density, then blit it 1:1 on every frame. Resampling
    // two 1122 x 1402 images each repaint was the editor's dominant cost and looked soft on Retina.
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const int width = juce::jmax(1, juce::roundToInt(getWidth() * scale));
    const int height = juce::jmax(1, juce::roundToInt(getHeight() * scale));
    if (enclosureCache.getWidth() != width || enclosureCache.getHeight() != height) {
        enclosureCache = juce::Image(juce::Image::RGB, width, height, false);
        juce::Graphics cache(enclosureCache);
        cache.fillAll(juce::Colour::fromRGB(28, 4, 7));
        cache.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        cache.addTransform(designToEditor().scaled(scale));
        if (shell.isValid()) cache.drawImage(shell, rectangle(0, 0, canvasWidth, canvasHeight));
        // Keep the original hardware light completely intact. No banner or control
        // extends into this reserved physical part of the enclosure.
        if (originalShell.isValid()) {
            juce::Path light; light.addEllipse(905, 92, 52, 55);
            cache.reduceClipRegion(light);
            cache.drawImage(originalShell, rectangle(0, 0, canvasWidth, canvasHeight));
        }
    }
    g.drawImage(enclosureCache, getLocalBounds().toFloat());
}

void BackScratchEditor::paint(juce::Graphics& g)
{
    paintEnclosure(g);
    g.addTransform(designToEditor());
    const auto display = scratchProcessor.displayState();
    drawPresetBrowser(g, display);
    if (!performPage) drawEditTools(g);
    drawPattern(g, display);
    if (performPage) drawPerformPage(g, display);
    drawPageTabs(g, display);
    drawPhraseControls(g);
    drawRandomize(g);
    drawSubChoice(g);
    drawFooter(g, display);
}

void BackScratchEditor::drawPresetBrowser(juce::Graphics& g, const BackScratchProcessor::DisplayState& display)
{
    for (const auto control : {Control::load}) {
        const auto box = keyArtBounds(control);
        const bool active = hovered == control;
        if (active) {
            g.setColour(cream.withAlpha(0.10f));
            g.fillRoundedRectangle(box, 7.0f);
        }
        drawText(g, "LOAD", box, 19, active ? cyan : cream);
        vfd::ui::paintHeld(g, box, pressed == control && hovered == control);
    }

    const bool generated = display.generated;
    const auto& preset = factoryPresets()[static_cast<size_t>(display.factoryIndex)];
    const bool usingLiveInput = display.playing && display.scratchActive && !display.historyReady;
    const int bankIndex = scratchProcessor.selectedBankPreset();
    const auto& bank = bankPresets();
    const bool bankNamed = bankIndex >= 0 && bankIndex < static_cast<int>(bank.size()) && !editPreview
        && scratchProcessor.currentPresetName() == juce::String(bank[static_cast<size_t>(bankIndex)].name);
    const int selectedSlot = scratchProcessor.selectedSlot();
    const auto slotName = [](int slot) { return juce::String::charToString(static_cast<juce::juce_wchar>('A' + slot)); };
    const auto category = selectedSlot > 0 ? "SLOT " + slotName(selectedSlot) + (scratchProcessor.slotFilled(selectedSlot) ? "" : " / EMPTY")
        : bankNamed ? juce::String(bank[static_cast<size_t>(bankIndex)].folder).replace("/", " / ").toUpperCase()
        : display.edited || editPreview.has_value() ? juce::String("EDITED PATTERN")
        : generated ? juce::String("GENERATED PATTERN")
        : juce::String(preset.category) + " / " + juce::String(display.factoryIndex + 1).paddedLeft('0', 2) + " OF 75";
    const auto rollNames = std::array<const char*, 4> {"1/8", "1/16", "1/32", "1/16T"};
    const auto eyebrow = statusLine.isNotEmpty() ? statusLine
        : editTool == Control::pencil && !performPage ? (drawMode == DrawMode::free ? juce::String("FREE DRAW / FOLLOW YOUR HAND")
            : drawMode == DrawMode::line ? juce::String("LINE / DRAG TWO POINTS")
            : drawMode == DrawMode::curve ? juce::String("CURVE / DRAG A SWEEP")
            : (rollStyle == RollStyle::accelerate ? juce::String("ACCELERATING ROLL")
               : (rollStyle == RollStyle::reverse ? juce::String("REVERSE ROLL ") : rollStyle == RollStyle::chopped
                    ? juce::String("CHOPPED ROLL ") : juce::String("ROLL "))
                 + rollNames[static_cast<size_t>(std::clamp(rollRate, 0, 3))]) + " / DRAG ACROSS")
        : editTool == Control::eraser && !performPage ? juce::String("ERASE / DRAG TO RESTORE AUDIO")
        : category + (usingLiveInput ? " / LIVE INPUT" : "")
            + (display.chainLength > 1 ? " / CHAIN PLAYING " + slotName(display.slot) : juce::String {});
    drawStatus(g, eyebrow, statusLine.isNotEmpty() && statusIsError ? juce::Colour::fromRGB(255, 164, 153) : cyan);
    const bool sameIdentity = display.edited == scratchProcessor.hasCustomPattern()
        && generated == scratchProcessor.isGenerated()
        && (generated ? display.seed == scratchProcessor.generationSeed()
                      : display.factoryIndex == scratchProcessor.selectedFactoryPreset()
                            && display.seed == scratchProcessor.variationSeed())
        && display.durationChoice == scratchProcessor.phraseDurationChoice()
        && display.timingChoice == scratchProcessor.phraseTimingChoice()
        && display.pattern.gridOffset == scratchProcessor.patternShiftSteps();
    auto name = editPreview ? juce::String("Edited Scratch") : selectedSlot > 0 ? scratchProcessor.currentPresetName()
                            : sameIdentity ? scratchProcessor.currentPresetName()
                            : display.edited ? juce::String("Edited Scratch")
                            : generated ? juce::String("New Scratch") : juce::String(preset.name);
    if (editPreview || name == "Edited Scratch") name += " *";
    const auto nameBox = typeRestore::presetName();
    const auto dropdown = typeRestore::presetDropdown();
    g.setColour(cream);
    g.setFont(typeRestore::font(italicTypeface, typeRestore::presetHeight));
    g.drawText(name, nameBox, juce::Justification::centredLeft, true);
    juce::Path chevron;
    const auto c = dropdown.getCentre();
    chevron.startNewSubPath(c.x - 6, c.y - 3); chevron.lineTo(c.x, c.y + 3); chevron.lineTo(c.x + 6, c.y - 3);
    g.setColour(cyan); g.strokePath(chevron, juce::PathStrokeType(2));
    vfd::ui::paintHeld(g, dropdown, pressed == Control::presets && hovered == Control::presets);
    for (const auto control : {Control::randomPreset, Control::previous, Control::next, Control::save}) {
        const auto box = keyArtBounds(control);
        g.setColour(cyan.withAlpha(hovered == control ? 0.18f : 0.05f));
        g.fillRoundedRectangle(box, 9.0f);
        g.setColour(cream.withAlpha(0.22f));
        g.drawRoundedRectangle(box, 9.0f, 1.0f);
        vfd::ui::paintHeld(g, box, pressed == control && hovered == control);
        if (control == Control::save) {
            drawText(g, "SAVE", box, 19, hovered == control ? cyan : cream);
            continue;
        }
        const auto c = box.getCentre();
        juce::Path arrow;
        g.setColour(cream);
        if (control == Control::randomPreset) {
            vfd::ui::drawShuffle(g, box.reduced(12), cream);
            vfd::ui::paintHeld(g, box, pressed == control && hovered == control);
            continue;
        }
        const float direction = control == Control::previous ? -1.0f : 1.0f;
        arrow.startNewSubPath(c.x - direction * 4, c.y - 8);
        arrow.lineTo(c.x + direction * 4, c.y);
        arrow.lineTo(c.x - direction * 4, c.y + 8);
        g.strokePath(arrow, juce::PathStrokeType(2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

void BackScratchEditor::drawEditTools(juce::Graphics& g)
{
    for (const auto control : {Control::pencil, Control::drawOptions, Control::shapes,
                               Control::eraser, Control::undo, Control::redo}) {
        const auto box = keyArtBounds(control);
        const bool selected = editTool == control || (control == Control::drawOptions && editTool == Control::pencil);
        const bool enabled = control == Control::undo ? scratchProcessor.canUndoPatternEdit()
            : control == Control::redo ? scratchProcessor.canRedoPatternEdit() : true;
        const bool down = pressed == control && hovered == control;
        const bool split = control == Control::pencil || control == Control::drawOptions;
        g.setColour(cyan.withAlpha(selected ? 0.20f : hovered == control && enabled ? 0.10f : 0.025f));
        if (split) {
            juce::Graphics::ScopedSaveState clip(g);
            g.reduceClipRegion(box.toNearestInt());
            g.fillRoundedRectangle(keyArtBounds(Control::pencil).getUnion(keyArtBounds(Control::drawOptions)), 7.0f);
            g.setColour((selected ? cyan : cream).withAlpha(selected ? 0.65f : 0.16f));
            g.drawRoundedRectangle(keyArtBounds(Control::pencil).getUnion(keyArtBounds(Control::drawOptions)).reduced(0.5f), 6.5f, 1.0f);
        } else {
            g.fillRoundedRectangle(box, 7.0f);
            g.setColour((selected ? cyan : cream).withAlpha(selected ? 0.65f : enabled ? 0.16f : 0.06f));
            g.drawRoundedRectangle(box.reduced(0.5f), 6.5f, 1.0f);
        }
        vfd::ui::paintHeld(g, box, down);
        const bool historyKey = control == Control::undo || control == Control::redo;
        const auto colour = (selected ? cyan : cream).withAlpha(historyKey ? (enabled ? 0.70f : 0.30f) : 1.0f);
        g.setColour(colour);
        const auto c = (control == Control::pencil ? juce::Point<float>(box.getX() + 20, box.getCentreY())
                                                    : box.getCentre()).translated(0, down ? 1.0f : 0.0f);
        juce::Path symbol;
        if (control == Control::drawOptions || control == Control::shapes) {
            const float x = control == Control::shapes ? box.getRight() - 13 : c.x;
            symbol.startNewSubPath(x - 4, c.y - 2);
            symbol.lineTo(x, c.y + 2);
            symbol.lineTo(x + 4, c.y - 2);
            if (control == Control::drawOptions) {
                g.setColour(cyan.withAlpha(0.20f));
                g.drawVerticalLine(juce::roundToInt(box.getX()), box.getY() + 8, box.getBottom() - 8);
            } else {
                drawText(g, "SHAPES", box.withTrimmedLeft(8).withTrimmedRight(24), 16, cream);
            }
        } else if (control == Control::pencil) {
            if (drawMode == DrawMode::free) {
                symbol.startNewSubPath(c.x - 9, c.y + 9);
                symbol.lineTo(c.x - 7, c.y + 2);
                symbol.lineTo(c.x + 5, c.y - 10);
                symbol.lineTo(c.x + 10, c.y - 5);
                symbol.lineTo(c.x - 2, c.y + 7);
                symbol.closeSubPath();
                symbol.startNewSubPath(c.x + 2, c.y - 7);
                symbol.lineTo(c.x + 7, c.y - 2);
            } else if (drawMode == DrawMode::roll) {
                // A small staircase: the same slice read again and again.
                symbol.startNewSubPath(c.x - 10, c.y + 7);
                for (int step = 0; step < 4; ++step) {
                    const float x = c.x - 10 + step * 5.0f;
                    symbol.lineTo(x + 5.0f, c.y + 7 - (step + 1) * 4.0f);
                    symbol.lineTo(x + 5.0f, c.y + 7);
                }
            } else {
                symbol.startNewSubPath(c.x - 9, c.y + 6);
                if (drawMode == DrawMode::curve)
                    symbol.cubicTo(c.x, c.y + 6, c.x - 1, c.y - 6, c.x + 9, c.y - 6);
                else symbol.lineTo(c.x + 9, c.y - 6);
                g.fillEllipse(c.x - 11, c.y + 4, 4, 4);
                g.fillEllipse(c.x + 7, c.y - 8, 4, 4);
            }
            drawText(g, drawMode == DrawMode::free ? "FREE" : drawMode == DrawMode::line ? "LINE"
                        : drawMode == DrawMode::curve ? "CURVE" : "ROLL",
                     box.withTrimmedLeft(38).withTrimmedRight(7), 16, colour);
        } else if (control == Control::eraser) {
            symbol.startNewSubPath(c.x - 10, c.y + 2);
            symbol.lineTo(c.x + 2, c.y - 10);
            symbol.lineTo(c.x + 11, c.y - 1);
            symbol.lineTo(c.x + 1, c.y + 9);
            symbol.lineTo(c.x - 3, c.y + 9);
            symbol.closeSubPath();
            symbol.startNewSubPath(c.x - 5, c.y - 3);
            symbol.lineTo(c.x + 4, c.y + 6);
            symbol.startNewSubPath(c.x - 1, c.y + 10);
            symbol.lineTo(c.x + 11, c.y + 10);
        } else {
            const float d = control == Control::undo ? 1.0f : -1.0f;
            symbol.startNewSubPath(c.x - d * 9, c.y - 3);
            symbol.cubicTo(c.x + d * 9, c.y - 13, c.x + d * 15, c.y + 10, c.x + d, c.y + 9);
            symbol.startNewSubPath(c.x - d * 3, c.y - 10);
            symbol.lineTo(c.x - d * 9, c.y - 3);
            symbol.lineTo(c.x - d * 1, c.y + 1);
        }
        g.setColour(colour);
        g.strokePath(symbol, juce::PathStrokeType(2.1f, juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));
    }
}

void BackScratchEditor::drawPattern(juce::Graphics& g, const BackScratchProcessor::DisplayState& display)
{
    if (performPage) return;
    const auto& pattern = editPreview ? *editPreview : display.pattern;
    const double phraseBeats = pattern.beats;
    const auto plot = patternBounds();
    const auto graph = plot;
    const double barBeats = std::clamp(display.barBeats, 0.25, 16.0);
    // The nudge controls and the display share exactly sixteen cells at every
    // duration, including dotted and triplet phrases.
    for (int cell = 0; cell <= patternGridDivisions; ++cell) {
        g.setColour(cyan.withAlpha(cell % 4 == 0 ? 0.16f : 0.07f));
        g.drawVerticalLine(juce::roundToInt(graph.getX() + static_cast<float>(cell)
                                         / patternGridDivisions * graph.getWidth()),
                           graph.getY(), graph.getBottom());
    }
    for (int row = 0; row <= 4; ++row) {
        g.setColour(cyan.withAlpha(row == 0 || row == 4 ? 0.13f : 0.06f));
        g.drawHorizontalLine(juce::roundToInt(graph.getY() + row * graph.getHeight() / 4),
                             graph.getX(), graph.getRight());
    }
    const double labelStride = phraseBeats >= barBeats ? barBeats : 1.0;
    for (int index = 0; index * labelStride < phraseBeats; ++index)
        drawText(g, juce::String(index + 1),
                 rectangle(graph.getX() + static_cast<float>(index * labelStride / phraseBeats) * graph.getWidth() + 3,
                           graph.getBottom() + 6,
                           std::min(1.0f, static_cast<float>(labelStride / phraseBeats)) * graph.getWidth() - 5, 18),
                 13, cream.withAlpha(0.4f), juce::Justification::centredLeft);
    const double maxDelay = editPreview ? editDelayRange : graphDelayRange(pattern);
    if (editTool == Control::eraser && graphHovered) {
        const auto x = std::clamp(graphHover.x, graph.getX(), graph.getRight());
        const int cell = std::clamp(static_cast<int>((x - graph.getX()) / graph.getWidth()
                                                   * patternGridDivisions), 0, patternGridDivisions - 1);
        const float width = graph.getWidth() / patternGridDivisions;
        g.setColour((editTool == Control::eraser ? red : cyan).withAlpha(0.10f));
        g.fillRect(rectangle(graph.getX() + cell * width, graph.getY(), width, graph.getHeight()));
    }
    const double offset = patternOffsetBeats(pattern);
    // Split only the visible spans where they wrap across the display edge.
    // Their source coordinates remain intact so a curved gesture does not
    // change its shape when part of it moves onto the other side of the graph.
    for (int segment = 0; segment < pattern.count; ++segment) {
        const auto& part = pattern.segments[static_cast<size_t>(segment)];
        if (part.end <= part.start || pattern.beats <= 0) continue;
        for (int wrap = 0; wrap <= 1; ++wrap) {
            const double start = std::max(0.0, part.start + offset - wrap * pattern.beats);
            const double end = std::min(pattern.beats, part.end + offset - wrap * pattern.beats);
            if (end <= start) continue;
            std::array<juce::Point<float>, 33> points;
            std::array<float, 33> gates;
            juce::Path line;
            for (int sample = 0; sample <= 32; ++sample) {
                const double beat = start + (end - start) * sample / 32.0;
                const double source = beat + wrap * pattern.beats - offset;
                const auto value = evaluatePatternSegment(pattern, segment, source);
                const auto point = juce::Point<float>(
                    graph.getX() + static_cast<float>(beat / pattern.beats) * graph.getWidth(),
                    graph.getBottom() - static_cast<float>(value.delayBeats / maxDelay) * graph.getHeight());
                points[static_cast<size_t>(sample)] = point;
                gates[static_cast<size_t>(sample)] = value.gate;
                if (sample == 0) line.startNewSubPath(point); else line.lineTo(point);
            }
            // Faint strokes retain the shape of closed gates; brightness shows
            // the audible part of the gesture instead of lighting muted chops.
            g.setColour((part.wet > 0.001f ? cyan : cream).withAlpha(part.wet > 0.001f ? 0.13f : 0.30f));
            g.strokePath(line, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
            if (part.wet <= 0.001f) continue;
            const int chunks = std::abs(part.gateStart - part.gateEnd) < 0.001f ? 1 : 8;
            const int pointsPerChunk = 32 / chunks;
            for (int chunk = 0; chunk < chunks; ++chunk) {
                const int first = chunk * pointsPerChunk, last = (chunk + 1) * pointsPerChunk;
                juce::Path audible;
                audible.startNewSubPath(points[static_cast<size_t>(first)]);
                for (int point = first + 1; point <= last; ++point)
                    audible.lineTo(points[static_cast<size_t>(point)]);
                const float gate = std::clamp((gates[static_cast<size_t>(first)]
                                               + gates[static_cast<size_t>(last)]) * 0.5f, 0.0f, 1.0f);
                if (gate < 0.001f) continue;
                g.setColour(cyan.withAlpha(0.07f * gate));
                g.strokePath(audible, juce::PathStrokeType(13.0f));
                g.setColour(cyan.withAlpha(0.13f * gate));
                g.strokePath(audible, juce::PathStrokeType(7.0f));
                g.setColour(cyan.withAlpha(0.96f * gate));
                g.strokePath(audible, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved,
                                                         juce::PathStrokeType::rounded));
            }
        }
    }
    // Play Every and Engage: a resting phrase is dimmed, so it is obvious the
    // pattern is waiting rather than broken.
    const bool resting = !display.engaged || (display.playing && !display.cycleActive);
    if (resting) {
        g.setColour(deep.withAlpha(0.55f));
        g.fillRect(graph);
    }
    if (resting || display.every > 1) {
        const auto text = !display.engaged ? juce::String("STANDBY / PRESS ENGAGE")
            : (display.playing && !display.cycleActive ? juce::String("WAITING / ") : juce::String())
              + "PLAYS " + playEveryText(display.every, display.durationChoice);
        // A small screen label on its own dark plate, readable over any curve.
        const auto font = typeRestore::font(regularTypeface, 14);
        const float width = juce::GlyphArrangement::getStringWidth(font, text) + 18.0f;
        const auto plate = rectangle(graph.getRight() - width - 6.0f, graph.getY() + 6.0f, width, 22.0f);
        g.setColour(deep.withAlpha(0.88f));
        g.fillRoundedRectangle(plate, 5.0f);
        g.setColour((resting ? cream : cyan).withAlpha(0.3f));
        g.drawRoundedRectangle(plate, 5.0f, 1.0f);
        drawText(g, text, plate, 14, resting ? cream.withAlpha(0.85f) : cyan.withAlpha(0.85f));
    }
    if (display.playing) {
        const float phase = std::clamp(display.phase, 0.0f, 1.0f);
        const float x = graph.getX() + phase * graph.getWidth();
        g.setColour(cream.withAlpha(0.08f));
        g.fillRect(rectangle(graph.getX(), graph.getY(), x - graph.getX(), graph.getHeight()));
        g.setColour(cream.withAlpha(0.8f));
        g.drawVerticalLine(juce::roundToInt(x), plot.getY() + 7, plot.getBottom() - 7);
        g.fillEllipse(x - 3, graph.getBottom() + 8, 6, 6);
        const auto active = editPreview ? evaluatePattern(pattern, phase * pattern.beats) : display.activeSample;
        const float y = graph.getBottom() - static_cast<float>(active.delayBeats / maxDelay) * graph.getHeight();
        g.setColour(cream.withAlpha(active.wet > 0.001f ? 0.2f + active.gate * 0.8f : 0.5f));
        g.fillEllipse(x - 4, y - 4, 8, 8);
    }
    if (editTool != Control::none) {
        g.setColour((editTool == Control::eraser ? red : cyan).withAlpha(graphHovered ? 0.55f : 0.25f));
        g.drawRect(graph, 1.0f);
        if (graphHovered && editTool == Control::pencil) {
            const double phase = editPreview ? strokePhase
                : std::clamp(static_cast<double>((graphHover.x - graph.getX()) / graph.getWidth()), 0.0, 1.0);
            const double depth = editPreview ? strokeDelay
                : std::clamp(static_cast<double>((graph.getBottom() - graphHover.y) / graph.getHeight()), 0.0, 1.0) * maxDelay;
            const float x = graph.getX() + static_cast<float>(phase) * graph.getWidth();
            const float y = graph.getBottom() - static_cast<float>(depth / maxDelay) * graph.getHeight();
            g.setColour(cyan.withAlpha(0.23f));
            g.drawHorizontalLine(juce::roundToInt(y), graph.getX(), graph.getRight());
            g.drawVerticalLine(juce::roundToInt(x), graph.getY(), graph.getBottom());
            g.setColour(cyan);
            g.drawEllipse(x - 4.0f, y - 4.0f, 8.0f, 8.0f, 1.3f);
        }
        if (drawMode == DrawMode::roll && editTool == Control::pencil && graphHovered && !editPreview) {
            // Preview the slice a roll would repeat.
            const double grain = rollGrainPhase();
            const float x = std::clamp(graphHover.x, graph.getX(), graph.getRight());
            g.setColour(cyan.withAlpha(0.12f));
            g.fillRect(rectangle(x, graph.getY(), static_cast<float>(grain) * graph.getWidth(), graph.getHeight()));
        }
    }
}

void BackScratchEditor::drawPageTabs(juce::Graphics& g, const BackScratchProcessor::DisplayState& display)
{
    g.setColour(cyan.withAlpha(0.17f));
    g.drawHorizontalLine(519, 230, 894);
    drawText(g, "PHRASE", rectangle(230, 522, 89, 25), 15, cream.withAlpha(0.55f), juce::Justification::centredLeft);
    drawNumber(g, BackScratchProcessor::durationLabel(display.durationChoice, display.timingChoice).toUpperCase(),
             rectangle(327, 520, 183, 27), 18, cyan, juce::Justification::centredLeft);
    // Two screen soft keys: the pattern graph and the PERFORM controls.
    for (const auto control : {Control::pagePattern, Control::pagePerform}) {
        const auto box = keyArtBounds(control);
        const bool on = (control == Control::pagePerform) == performPage;
        g.setColour(cyan.withAlpha(on ? 0.16f : hovered == control ? 0.09f : 0.03f));
        g.fillRoundedRectangle(box, 6.0f);
        g.setColour((on ? cyan : cream).withAlpha(on ? 0.6f : 0.18f));
        g.drawRoundedRectangle(box, 6.0f, 1.0f);
        drawText(g, control == Control::pagePattern ? "PATTERN" : "PERFORM", box, 15, on ? cyan : cream.withAlpha(0.7f));
        vfd::ui::paintHeld(g, box, pressed == control && hovered == control);
    }
    for (const auto control : {Control::shiftLeft, Control::shiftRight}) {
        const auto box = keyArtBounds(control);
        if (hovered == control || pressed == control) {
            g.setColour(cyan.withAlpha(0.08f));
            g.fillRoundedRectangle(box, 5.0f);
        }
        vfd::ui::paintHeld(g, box, pressed == control && hovered == control);
        const auto centre = box.getCentre();
        const float direction = control == Control::shiftLeft ? -1.0f : 1.0f;
        juce::Path arrow;
        arrow.startNewSubPath(centre.x - direction * 4, centre.y - 5);
        arrow.lineTo(centre.x + direction * 2, centre.y);
        arrow.lineTo(centre.x - direction * 4, centre.y + 5);
        g.setColour(hovered == control ? cyan : cream.withAlpha(0.7f));
        g.strokePath(arrow, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
    }
}

void BackScratchEditor::drawPerformPage(juce::Graphics& g, const BackScratchProcessor::DisplayState& display)
{
    auto& processor = scratchProcessor;
    const auto plate = [&](Control control) {
        const auto box = keyArtBounds(control);
        const bool over = hovered == control, down = pressed == control && over;
        g.setColour(control == Control::split || (control >= Control::slotA && control <= Control::slotH) ? deep : cyan.withAlpha(over ? 0.09f : 0.04f));
        g.fillRoundedRectangle(box, 7.0f);
        g.setColour(cream.withAlpha(over ? 0.34f : 0.16f));
        g.drawRoundedRectangle(box.reduced(0.5f), 6.5f, 1.0f);
        vfd::ui::paintHeld(g, box, down);
        return box;
    };
    const auto labelled = [&](Control control, const juce::String& label, const juce::String& value, bool dim = false) {
        const auto box = plate(control);
        drawText(g, label, box.withTrimmedTop(5).withHeight(17).reduced(8, 0), 14, cream.withAlpha(0.55f));
        drawNumber(g, value, box.withTrimmedTop(21).withHeight(27).reduced(6, 0), 19,
                   dim ? cream.withAlpha(0.35f) : cyan);
    };
    const auto led = [&](juce::Point<float> centre, juce::Colour colour, bool glow) {
        g.setColour(burgundy.withAlpha(0.8f));
        g.fillEllipse(centre.x - 6.3f, centre.y - 6.3f, 12.6f, 12.6f);
        if (glow) {
            g.setColour(colour.withAlpha(0.25f));
            g.fillEllipse(centre.x - 10.0f, centre.y - 10.0f, 20.0f, 20.0f);
        }
        g.setColour(colour);
        g.fillEllipse(centre.x - 5.0f, centre.y - 5.0f, 10.0f, 10.0f);
    };
    const auto choice = [&](const char* id) { return juce::roundToInt(processor.parameterValue(id)); };

    // ENGAGE: lime when heard, amber while waiting for the snap point.
    {
        const auto box = plate(Control::engage);
        const bool wanted = processor.isEngaged();
        const bool heard = display.engaged;
        const bool waiting = wanted != heard;
        const auto amber = juce::Colour::fromRGB(255, 176, 64);
        led({box.getX() + 22.0f, box.getCentreY()}, waiting ? amber : heard ? lime : burgundy.brighter(0.15f),
            heard || waiting);
        drawText(g, "ENGAGE", rectangle(box.getX() + 38, box.getY() + 6, box.getWidth() - 44, 24), 19,
                 heard ? cream : cream.withAlpha(0.7f), juce::Justification::centredLeft);
        drawText(g, waiting ? (wanted ? "SNAPS IN" : "SNAPS OUT") : heard ? "PLAYING" : "STANDBY",
                 rectangle(box.getX() + 38, box.getY() + 28, box.getWidth() - 44, 18), 14,
                 waiting ? amber : heard ? lime : cream.withAlpha(0.5f), juce::Justification::centredLeft);
    }
    static constexpr std::array<const char*, 5> snaps {"1/16", "1/8", "1/4", "1/2", "1 BAR"};
    labelled(Control::quantize, "SNAP", snaps[static_cast<size_t>(std::clamp(choice("engageQuantize"), 0, 4))]);
    {
        const bool on = processor.parameterValue("retrigger") > 0.5f;
        const auto box = plate(Control::retrigger);
        led({box.getX() + 18.0f, box.getCentreY()}, on ? lime : burgundy.brighter(0.15f), on);
        drawText(g, "RETRIG", rectangle(box.getX() + 30, box.getY() + 6, box.getWidth() - 34, 22), 17,
                 cream.withAlpha(on ? 1.0f : 0.7f), juce::Justification::centredLeft);
        drawText(g, on ? "RESTARTS" : "OFF", rectangle(box.getX() + 30, box.getY() + 28, box.getWidth() - 34, 18), 14,
                 on ? lime : cream.withAlpha(0.5f), juce::Justification::centredLeft);
    }
    static constexpr std::array<const char*, 4> plays {"EVERY", "EVERY 2ND", "EVERY 4TH", "EVERY 8TH"};
    labelled(Control::every, "PLAY", plays[static_cast<size_t>(std::clamp(choice("phraseEvery"), 0, 3))]);
    static constexpr std::array<const char*, 5> looks {"OFF", "1 BEAT", "1 BAR", "2 BARS", "4 BARS"};
    labelled(Control::lookback, "LOOK BACK", looks[static_cast<size_t>(std::clamp(choice("lookback"), 0, 4))]);

    // MIX, DEPTH, OUTPUT: drag sideways, Shift for fine, double-click resets.
    for (const auto control : {Control::mix, Control::depth, Control::output}) {
        const auto bar = *barFor(control);
        const float value = processor.parameterValue(bar.id);
        const auto box = plate(control);
        const auto text = control == Control::output ? (value > 0.04f ? "+" : "") + juce::String(std::abs(value) < 0.05f ? 0.0f : value, 1) + " dB"
                                                     : juce::String(juce::roundToInt(value)) + "%";
        drawText(g, control == Control::mix ? "MIX" : control == Control::depth ? "DEPTH" : "OUTPUT",
                 rectangle(box.getX() + 12, box.getY() + 5, 90, 22), 15, cream.withAlpha(0.6f), juce::Justification::centredLeft);
        drawNumber(g, text, rectangle(box.getRight() - 112, box.getY() + 4, 100, 24), 19, cyan, juce::Justification::centredRight);
        const auto track = rectangle(box.getX() + 12, box.getY() + 34, box.getWidth() - 24, 8);
        g.setColour(cream.withAlpha(0.10f));
        g.fillRoundedRectangle(track, 4.0f);
        const float fraction = (value - bar.low) / (bar.high - bar.low);
        const float origin = (bar.reset - bar.low) / (bar.high - bar.low);
        const float from = control == Control::mix ? 0.0f : std::min(origin, fraction);
        const float to = control == Control::mix ? fraction : std::max(origin, fraction);
        g.setColour(cyan.withAlpha(0.85f));
        g.fillRoundedRectangle(rectangle(track.getX() + from * track.getWidth(), track.getY(),
                                         std::max(2.0f, (to - from) * track.getWidth()), track.getHeight()), 4.0f);
        if (control != Control::mix) {
            g.setColour(cream.withAlpha(0.45f));
            g.fillRect(rectangle(track.getX() + origin * track.getWidth() - 0.75f, track.getY() - 3, 1.5f, track.getHeight() + 6));
        }
    }

    // Slots A-H: the selected slot is outlined; filled slots light; the slot
    // being heard glows.
    const int selected = processor.selectedSlot();
    for (int slot = 0; slot < BackScratchProcessor::slotCount; ++slot) {
        const auto control = static_cast<Control>(static_cast<int>(Control::slotA) + slot);
        const auto box = plate(control);
        const bool heard = display.slot == slot && display.playing;
        if (heard) {
            g.setColour(cyan.withAlpha(0.20f));
            g.fillRoundedRectangle(box, 7.0f);
        }
        if (slot == selected) {
            g.setColour(cyan.withAlpha(0.85f));
            g.drawRoundedRectangle(box.reduced(1.0f), 6.0f, 1.8f);
        }
        const bool filled = processor.slotFilled(slot);
        drawText(g, juce::String::charToString(static_cast<juce::juce_wchar>('A' + slot)), box.withTrimmedTop(14), 21,
                 filled ? cream : cream.withAlpha(0.35f));
        g.setColour(filled ? lime : burgundy.brighter(0.25f));
        g.fillEllipse(box.getCentreX() - 3.0f, box.getY() + 7.0f, 6.0f, 6.0f);
    }
    static constexpr std::array<const char*, 4> chains {"OFF", "A-B", "A-D", "A-H"};
    labelled(Control::chain, "CHAIN", chains[static_cast<size_t>(std::clamp(choice("slotChain"), 0, 3))]);
    static constexpr std::array<const char*, 4> splits {"120 Hz", "160 Hz", "200 Hz", "300 Hz"};
    labelled(Control::split, "SUB SPLIT", splits[static_cast<size_t>(std::clamp(choice("subSplit"), 0, 3))], !processor.keepSub());
    const int mode = processor.historyMode();
    const auto seconds = juce::String(juce::roundToInt(processor.historySeconds())) + " s";
    labelled(Control::history, "HISTORY", mode == 0 ? "AUTO " + seconds : seconds);
}

void BackScratchEditor::drawPhraseControls(juce::Graphics& g)
{
    drawText(g, "LENGTH", rectangle(291, 620, 232, 28), 22, burgundy.darker(0.3f));
    drawNumber(g, scratchProcessor.phraseDurationLabel().toUpperCase(), rectangle(281, 953, 254, 32),
             26, burgundy.darker(0.3f));
    const auto box = controlBounds(Control::phraseLock);
    const bool locked = scratchProcessor.phraseLocked();
    if (locked || hovered == Control::phraseLock) {
        g.setColour(cream.withAlpha(locked ? 0.62f : 0.25f));
        g.fillRoundedRectangle(box.reduced(3), 9.0f);
    }
    g.setColour(burgundy.withAlpha(locked ? 1.0f : 0.65f));
    drawLock(g, box.getCentre(), locked);
    vfd::ui::paintHeld(g, box, pressed == Control::phraseLock && hovered == Control::phraseLock);
    for (const auto control : {Control::dotted, Control::triplet}) {
        const auto button = controlBounds(control);
        const int timing = control == Control::dotted ? 1 : 2;
        const bool on = scratchProcessor.phraseTimingChoice() == timing;
        const bool down = pressed == control && hovered == control;
        g.setColour(burgundy.withAlpha(0.12f));
        g.fillRoundedRectangle(button.translated(0, 2), 9.0f);
        g.setGradientFill(juce::ColourGradient(cream.withAlpha(on ? 0.68f : 0.44f),
                                              button.getTopLeft(), cream.withAlpha(0.25f),
                                              button.getBottomLeft(), false));
        g.fillRoundedRectangle(button, 9.0f);
        g.setColour(cream.withAlpha(hovered == control ? 0.85f : 0.42f));
        g.drawRoundedRectangle(button.reduced(0.5f), 8.5f, 1.0f);
        const auto lamp = rectangle(button.getX() + 11, button.getCentreY() - 4, 8, 8);
        g.setColour(burgundy.withAlpha(0.7f));
        g.fillEllipse(lamp.expanded(1.3f));
        if (on) {
            g.setColour(lime.withAlpha(0.23f));
            g.fillEllipse(lamp.expanded(4.0f));
        }
        g.setColour(on ? lime : burgundy.darker(0.15f));
        g.fillEllipse(lamp);
        drawText(g, control == Control::dotted ? "DOTTED" : "TRIPLET", button.withTrimmedLeft(27).withTrimmedRight(6),
                 17, burgundy.darker(0.35f));
        vfd::ui::paintHeld(g, button, down);
    }
}

void BackScratchEditor::drawRandomize(juce::Graphics& g)
{
    const auto box = controlBounds(Control::randomize);
    const bool down = pressed == Control::randomize && hovered == Control::randomize;
    if (down || hovered == Control::randomize || flash > 0) {
        g.setColour((down ? midnight : juce::Colours::white).withAlpha(down ? 0.10f : 0.10f + flash * 0.10f));
        g.fillRoundedRectangle(box.reduced(6), 23.0f);
    }
    const float offset = down ? 2.0f : 0.0f;
    vfd::ui::drawDie(g, rectangle(box.getCentreX() - 22.5f, box.getY() + 22.5f + offset, 45, 45), lime, midnight);
    drawText(g, "RANDOMIZE", rectangle(box.getX() + 12, box.getBottom() - 60 + offset, box.getWidth() - 24, 41),
             32, midnight, juce::Justification::centred, true);
}

void BackScratchEditor::drawSubChoice(juce::Graphics& g)
{
    const bool on = scratchProcessor.keepSub();
    drawText(g, vfd::ui::words::subSafe, rectangle(228, 1040, 276, 36), 22, burgundy.darker(0.3f), juce::Justification::centredLeft);
    const auto track = rectangle(229, 1099, 125, 45);
    g.setColour(cream.withAlpha(0.6f));
    g.fillRoundedRectangle(track.expanded(2), 24.0f);
    g.setGradientFill(juce::ColourGradient(burgundy.darker(0.4f), track.getTopLeft(), burgundy, track.getBottomLeft(), false));
    g.fillRoundedRectangle(track, 22.5f);
    g.setColour(on ? lime.withAlpha(0.7f) : cream.withAlpha(0.12f));
    g.drawRoundedRectangle(track.reduced(1), 21.5f, 1.2f);
    const auto cap = rectangle(on ? track.getRight() - 40 : track.getX() + 4, track.getY() + 4, 37, 37);
    g.setGradientFill(juce::ColourGradient(cream.brighter(0.24f), cap.getTopLeft(), cream.darker(0.13f), cap.getBottomRight(), false));
    g.fillEllipse(cap);
    g.setColour(cream.brighter(0.3f)); g.drawEllipse(cap.reduced(2), 1.0f);
    drawText(g, on ? "ON" : "OFF", on ? track.withTrimmedRight(44) : track.withTrimmedLeft(44), 17, on ? lime : cream);
    drawText(g, on ? "Original lows" : "Full range", rectangle(373, 1098, 173, 46),
             21, burgundy.darker(0.3f), juce::Justification::centredLeft);
    if (hovered == Control::keepSub) {
        g.setColour(burgundy.withAlpha(0.15f));
        g.drawRoundedRectangle(controlBounds(Control::keepSub).reduced(3), 11.0f, 1.0f);
    }
    vfd::ui::paintHeld(g, controlBounds(Control::keepSub), pressed == Control::keepSub && hovered == Control::keepSub);
}

void BackScratchEditor::drawFooter(juce::Graphics& g, const BackScratchProcessor::DisplayState& display)
{
    const bool playing = display.playing;
    const bool bypassed = scratchProcessor.parameters().getRawParameterValue("bypass")->load() > 0.5f;
    drawNumber(g, juce::String(display.tempoBpm, 0) + " BPM", rectangle(581, 1056, 145, 26),
             18, cream, juce::Justification::centredLeft);
    drawText(g, bypassed ? "BYPASS" : playing ? "SYNC" : "READY", rectangle(779, 1056, 112, 26),
             16, playing && !bypassed ? lime : cyan, juce::Justification::centredRight);
    for (int channel = 0; channel < 2; ++channel) {
        drawText(g, channel == 0 ? "L" : "R", rectangle(581, 1103 + channel * 24.0f, 23, 18),
                 14, cream.withAlpha(0.65f), juce::Justification::centredLeft);
        const float level = std::clamp(meterLevels[static_cast<size_t>(channel)], 0.0f, 1.0f);
        for (int bar = 0; bar < 14; ++bar) {
            g.setColour(bar < auditUi::meterSegments(level) ? cyan : cream.withAlpha(0.10f));
            g.fillRect(rectangle(612 + bar * 19.5f, 1106 + channel * 24.0f, 14, 12));
        }
    }
}

void BackScratchEditor::timerCallback()
{
    if (editPreview) {
        const auto current = scratchProcessor.currentPattern();
        if (std::abs(current.beats - editPreview->beats) > 1.0e-8
            || current.gridOffset != editPreview->gridOffset)
            finishGridGesture(false);
    }
    const auto now = vfd::ui::monotonicMs();
    const auto elapsed = lastTickMs == 0 ? 33.0 : double(now - lastTickMs);
    lastTickMs = now;
    const auto nextFlash = auditUi::flashAt(flashStarted, now);
    if (nextFlash != flash) { flash = nextFlash; repaintDesign(controlBounds(Control::randomize)); }
    bool metersChanged = false;
    for (size_t channel = 0; channel < meterLevels.size(); ++channel) {
        const auto next = auditUi::meterRelease(meterLevels[channel], scratchProcessor.consumeOutputPeak(int(channel)), elapsed);
        // Invalidate only a changed segment, including the final settled frame.
        metersChanged = metersChanged || auditUi::meterSegments(next) != auditUi::meterSegments(meterLevels[channel]);
        meterLevels[channel] = next;
    }
    if (metersChanged) repaintDesign(rectangle(580, 1095, 316, 63));
    const auto d = scratchProcessor.displayState();
    const bool moving = scratchProcessor.audioRunning() && idlePolicy.markersMoving(scratchProcessor.uiAudioActivity(), now);
    std::uint64_t signature = 1469598103934665603ULL;
    const auto hash = [&signature](const auto& value) {
        const auto* bytes = reinterpret_cast<const unsigned char*>(&value);
        for (size_t i = 0; i < sizeof(value); ++i) signature = (signature ^ bytes[i]) * 1099511628211ULL;
    };
    for (auto* parameter : scratchProcessor.getParameters()) hash(parameter->getValue());
    hash(scratchProcessor.currentPresetName().hashCode64()); hash(scratchProcessor.historyMode());
    hash(scratchProcessor.historySeconds()); hash(scratchProcessor.canUndoPatternEdit()); hash(scratchProcessor.canRedoPatternEdit());
    if (signature != controlSignature) {
        controlSignature = signature;
        repaintDesign(rectangle(222, 181, 680, 378));
        repaintDesign(rectangle(220, 605, 673, 394));
        repaintDesign(rectangle(220, 1034, 674, 130));
    }
    signature = 1469598103934665603ULL;
    hash(d.playing); hash(d.engaged); hash(d.historyReady); hash(d.scratchActive); hash(d.cycleActive);
    hash(d.slot); hash(juce::roundToInt(d.tempoBpm)); hash(d.barBeats); hash(d.pattern.beats); hash(d.pattern.count);
    hash(d.pattern.gridOffset); hash(d.pattern.editingRange);
    for (int i = 0; i < d.pattern.count; ++i) {
        const auto& part = d.pattern.segments[size_t(i)];
        hash(part.start); hash(part.end); hash(part.delayStart); hash(part.delayEnd);
        hash(part.gateStart); hash(part.gateEnd); hash(part.wet); hash(part.curved); hash(part.curveStart); hash(part.curveEnd);
    }
    if (signature != displaySignature) {
        displaySignature = signature;
        repaintDesign(rectangle(222, 181, 680, 378));
        repaintDesign(rectangle(580, 1034, 316, 56));
    }
    if (!performPage && moving && d.playing && d.phase != lastMarkerPhase)
        repaintDesign(patternBounds().withHeight(204));
    lastMarkerPhase = d.phase;
    const int interval = idlePolicy.pollIntervalMs(isShowing());
    if (getTimerInterval() != interval) startTimer(interval);
}

void BackScratchEditor::updateHover(juce::Point<float> p)
{
    const auto previous = hovered;
    const bool previousGraph = graphHovered;
    const auto previousPoint = graphHover;
    graphHover = designPoint(p);
    graphHovered = !performPage && patternHitTest(graphHover);
    hovered = controlAt(graphHover);
    const bool disabled = (hovered == Control::undo && !scratchProcessor.canUndoPatternEdit())
        || (hovered == Control::redo && !scratchProcessor.canRedoPatternEdit());
    setMouseCursor(editTool != Control::none && (graphHovered || editPreview)
        ? juce::MouseCursor::CrosshairCursor
        : barFor(hovered) ? juce::MouseCursor::LeftRightResizeCursor
        : hovered == Control::none || disabled ? juce::MouseCursor::NormalCursor
                                               : juce::MouseCursor::PointingHandCursor);
    if (previous != hovered) {
        if (previous != Control::none) repaintDesign(controlBounds(previous).expanded(2));
        if (hovered != Control::none) repaintDesign(controlBounds(hovered).expanded(2));
    }
    if (editTool != Control::none && (previousGraph != graphHovered || (graphHovered && previousPoint != graphHover)))
        repaintDesign(patternBounds().expanded(2));
}

void BackScratchEditor::mouseMove(const juce::MouseEvent& e) { updateHover(e.position); }
void BackScratchEditor::mouseExit(const juce::MouseEvent&) { hovered = Control::none; graphHovered = false; repaint(); }
void BackScratchEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (draggingBar != Control::none) {
        dragBar(draggingBar, designPoint(e.position), e.mods.isShiftDown());
        return;
    }
    updateHover(e.position);
    if (editPreview) updateGridGesture(designPoint(e.position));
}

void BackScratchEditor::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) {
        // Right-click: slot keys offer copy/clear; the rest of the shell offers
        // the editor size.
        updateHover(e.position);
        const auto control = controlAt(designPoint(e.position));
        if (control >= Control::slotA && control <= Control::slotH)
            showSlotMenu(static_cast<int>(control) - static_cast<int>(Control::slotA));
        else if (control == Control::phraseLock) choosePhraseLock();
        else if (control == Control::none && !editPreview)
            showSizeMenu();
        return;
    }
    if (!e.mods.isLeftButtonDown()) return;
    // hostKeys gives the editor (and only the editor) keyboard focus on a click.
    idlePolicy.userInput(vfd::ui::monotonicMs());
    updateHover(e.position);
    if (editTool != Control::none && graphHovered) {
        pressed = Control::none;
        beginGridGesture(designPoint(e.position));
        return;
    }
    pressed = controlAt(designPoint(e.position));
    if (const auto bar = barFor(pressed)) {
        draggingBar = pressed;
        barStartValue = scratchProcessor.parameterValue(bar->id);
        barStartPoint = designPoint(e.position);
        barDrag.begin(barStartPoint.x, (barStartValue - bar->low) / (bar->high - bar->low));
        if (auto* parameter = scratchProcessor.parameters().getParameter(bar->id)) parameter->beginChangeGesture();
    }
    repaint();
}

void BackScratchEditor::mouseDoubleClick(const juce::MouseEvent& e)
{
    if (const auto control = controlAt(designPoint(e.position)); const auto bar = barFor(control))
        scratchProcessor.setValue(bar->id, bar->reset);
}

void BackScratchEditor::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto control = controlAt(designPoint(e.position));
    const auto bar = barFor(control);
    if (!bar) { juce::AudioProcessorEditor::mouseWheelMove(e, wheel); return; }
    const float delta = auditUi::barWheel(wheel.deltaX, wheel.deltaY, e.mods.isShiftDown(), wheel.isInertial, wheel.isReversed);
    if (delta == 0) return;
    scratchProcessor.setValue(bar->id, std::clamp(scratchProcessor.parameterValue(bar->id) + delta * (bar->high - bar->low), bar->low, bar->high));
    repaint();
}

void BackScratchEditor::mouseUp(const juce::MouseEvent& e)
{
    if (draggingBar != Control::none) {
        if (const auto bar = barFor(draggingBar))
            if (auto* parameter = scratchProcessor.parameters().getParameter(bar->id)) parameter->endChangeGesture();
        draggingBar = Control::none;
        pressed = Control::none;
        repaint();
        return;
    }
    if (editPreview) {
        if (e.mouseWasDraggedSinceMouseDown()) updateGridGesture(designPoint(e.position));
        finishGridGesture(true);
        updateHover(e.position);
        return;
    }
    const auto released = controlAt(designPoint(e.position));
    const auto action = pressed;
    pressed = Control::none;
    if (action != Control::none && action == released) activate(action);
    repaint();
}

double BackScratchEditor::graphDelayRange(const ScratchPattern& pattern) const noexcept
{
    if (editTool != Control::none || pattern.editingRange > 0.0)
        return patternEditingDelayRange(pattern);
    double range = 1.0e-6;
    for (int i = 0; i < pattern.count; ++i) {
        const auto& segment = pattern.segments[static_cast<size_t>(i)];
        range = std::max({range, segment.delayStart, segment.delayEnd});
    }
    return range;
}

void BackScratchEditor::beginGridGesture(juce::Point<float> point)
{
    if (!scratchProcessor.beginPatternEdit()) return;
    editPreview = scratchProcessor.currentPattern();
    gestureOriginal = editPreview;
    editDelayRange = patternEditingDelayRange(*editPreview);
    const auto graph = patternBounds();
    anchorPhase = strokePhase = std::clamp(static_cast<double>((point.x - graph.getX()) / graph.getWidth()), 0.0, 1.0);
    // Grid snap moves Line, Curve and Roll endpoints onto the sixteen cells.
    const bool snap = scratchProcessor.snapToGrid() && drawMode != DrawMode::free;
    if (snap || drawMode == DrawMode::roll)
        anchorPhase = strokePhase = snap ? std::round(strokePhase * patternGridDivisions) / patternGridDivisions : strokePhase;
    anchorDelay = strokeDelay = std::clamp(static_cast<double>((graph.getBottom() - point.y) / graph.getHeight()), 0.0, 1.0)
        * editDelayRange;
    const int cell = std::clamp(static_cast<int>(strokePhase * patternGridDivisions), 0, patternGridDivisions - 1);
    auto candidate = *editPreview;
    bool changed = false;
    if (editTool == Control::pencil && drawMode == DrawMode::roll) {
        // A click lays down one grain; dragging extends the roll.
        const double grain = rollGrainPhase();
        changed = drawPatternRoll(candidate, anchorPhase, std::min(1.0, anchorPhase + grain), grain, rollStyle);
    } else if (editTool == Control::pencil) {
        if (drawMode == DrawMode::free) {
            changed = freeDrawStroke.begin(*gestureOriginal, strokePhase, strokeDelay)
                && freeDrawStroke.render(candidate, &strokeDelay);
        } else {
            // A click leaves a small mark at the actual pointer height. The
            // subsequent drag is always rebuilt from the unmodified phrase.
            constexpr double halfMark = 1.0 / 256.0;
            changed = drawPatternLine(candidate, std::max(0.0, strokePhase - halfMark), strokeDelay,
                std::min(1.0, strokePhase + halfMark), strokeDelay, drawMode == DrawMode::curve, &strokeDelay);
        }
    } else {
        eraseCell = cell;
        changed = erasePatternGridCells(candidate, cell, cell);
    }
    if (changed && scratchProcessor.previewPatternEdit(candidate)) {
        editPreview = candidate;
        editDelayRange = std::max(editDelayRange, patternEditingDelayRange(candidate));
        statusLine.clear();
    } else {
        finishGridGesture(false);
    }
    repaint();
}

double BackScratchEditor::rollGrainPhase() const noexcept
{
    // Note values in quarter-note beats: 1/8, 1/16, 1/32 and 1/16 triplet.
    static constexpr std::array<double, 4> beats {0.5, 0.25, 0.125, 1.0 / 6.0};
    const double phrase = std::max(1.0e-3, scratchProcessor.phraseBeats());
    return std::clamp(beats[static_cast<size_t>(std::clamp(rollRate, 0, 3))] / phrase, 1.0e-3, 1.0);
}

void BackScratchEditor::updateGridGesture(juce::Point<float> point)
{
    if (!editPreview || !gestureOriginal) return;
    const auto current = scratchProcessor.currentPattern();
    if (std::abs(current.beats - editPreview->beats) > 1.0e-8
        || current.gridOffset != editPreview->gridOffset) {
        finishGridGesture(false);
        return;
    }
    const auto graph = patternBounds();
    double position = std::clamp(static_cast<double>((point.x - graph.getX()) / graph.getWidth()), 0.0, 1.0);
    if (scratchProcessor.snapToGrid() && drawMode != DrawMode::free && editTool == Control::pencil)
        position = std::round(position * patternGridDivisions) / patternGridDivisions;
    const double depth = std::clamp(static_cast<double>((graph.getBottom() - point.y) / graph.getHeight()), 0.0, 1.0)
        * editDelayRange;
    auto candidate = *editPreview;
    if (editTool == Control::pencil && drawMode == DrawMode::roll) {
        // Always rebuilt from the untouched phrase: dragging back shortens it.
        candidate = *gestureOriginal;
        const double grain = rollGrainPhase();
        const double end = std::abs(position - anchorPhase) < grain ? std::min(1.0, anchorPhase + grain) : position;
        if (drawPatternRoll(candidate, anchorPhase, end, grain, rollStyle) && scratchProcessor.previewPatternEdit(candidate)) {
            editPreview = candidate;
            strokePhase = position;
            editDelayRange = std::max(editDelayRange, patternEditingDelayRange(candidate));
        }
    } else if (editTool == Control::eraser) {
        const int cell = std::clamp(static_cast<int>(position * patternGridDivisions), 0, patternGridDivisions - 1);
        if (erasePatternGridCells(candidate, std::min(eraseCell, cell), std::max(eraseCell, cell))
            && scratchProcessor.previewPatternEdit(candidate)) {
            editPreview = candidate;
            eraseCell = cell;
        }
    } else {
        double applied = depth;
        bool changed = false;
        if (drawMode == DrawMode::free) {
            changed = freeDrawStroke.append(position, depth) && freeDrawStroke.render(candidate, &applied);
        } else {
            candidate = *gestureOriginal;
            if (std::abs(position - anchorPhase) > 1.0e-6)
                changed = drawPatternLine(candidate, anchorPhase, anchorDelay, position, depth,
                                          drawMode == DrawMode::curve, &applied);
            else {
                constexpr double halfMark = 1.0 / 256.0;
                changed = drawPatternLine(candidate, std::max(0.0, position - halfMark), depth,
                    std::min(1.0, position + halfMark), depth, drawMode == DrawMode::curve, &applied);
            }
        }
        if (changed && scratchProcessor.previewPatternEdit(candidate)) {
            editPreview = candidate;
            strokePhase = position;
            strokeDelay = applied;
        }
    }
    repaint();
}

void BackScratchEditor::finishGridGesture(bool commit)
{
    if (!editPreview) return;
    if (commit) scratchProcessor.commitPatternEdit();
    else scratchProcessor.cancelPatternEdit();
    editPreview.reset();
    gestureOriginal.reset();
    pressed = Control::none;
    repaint();
}

void BackScratchEditor::activate(Control control)
{
    idlePolicy.userInput(vfd::ui::monotonicMs());
    if (control == Control::drawOptions) {
        chooseDrawMode();
    } else if (control == Control::shapes) {
        chooseScratchShape();
    } else if (control == Control::pencil || control == Control::eraser) {
        editTool = editTool == control ? Control::none : control;
        statusLine.clear();
    } else if (control == Control::undo || control == Control::redo) {
        if (control == Control::undo) scratchProcessor.undoPatternEdit();
        else scratchProcessor.redoPatternEdit();
        statusLine.clear();
    } else if (control == Control::randomize) {
        scratchProcessor.randomizePattern();
        flashStarted = vfd::ui::monotonicMs();
        flash = 1.0f;
        statusLine.clear();
    } else if (control == Control::keepSub) {
        scratchProcessor.setKeepSub(!scratchProcessor.keepSub());
        statusLine.clear();
    } else if (control == Control::phraseLock) {
        scratchProcessor.setPhraseLocked(!scratchProcessor.phraseLocked());
        statusLine.clear();
    } else if (control == Control::dotted || control == Control::triplet) {
        const int timing = control == Control::dotted ? 1 : 2;
        scratchProcessor.setPhraseTimingChoice(scratchProcessor.phraseTimingChoice() == timing ? 0 : timing);
        statusLine.clear();
    } else if (control == Control::shiftLeft || control == Control::shiftRight) {
        scratchProcessor.shiftPattern(control == Control::shiftLeft ? -1 : 1);
        statusLine.clear();
    } else if (control == Control::previous || control == Control::next) {
        stepPreset(control == Control::next ? 1 : -1);
    } else if (control == Control::randomPreset) {
        loadRandomPreset();
    } else if (control == Control::presets) chooseFactoryPreset();
    else if (control == Control::save || control == Control::load) choosePresetFile(control == Control::save);
    else if (control == Control::pagePattern || control == Control::pagePerform) {
        finishGridGesture(false);
        performPage = control == Control::pagePerform;
        statusLine.clear();
    } else if (control == Control::engage) {
        scratchProcessor.setEngaged(!scratchProcessor.isEngaged());
    } else if (control == Control::retrigger) {
        scratchProcessor.setValue("retrigger", scratchProcessor.parameterValue("retrigger") > 0.5f ? 0.0f : 1.0f);
    } else if (control == Control::quantize || control == Control::every || control == Control::lookback
               || control == Control::chain || control == Control::split || control == Control::history) {
        chooseChoice(control);
    } else if (control >= Control::slotA && control <= Control::slotH) {
        scratchProcessor.selectSlot(static_cast<int>(control) - static_cast<int>(Control::slotA));
        statusLine.clear();
    }
    repaint();
}

void BackScratchEditor::choosePhraseLock()
{
    juce::PopupMenu menu;
    menu.addItem(1, vfd::ui::words::lock, true, scratchProcessor.phraseLocked());
    menu.addItem(2, "Reset length to 1 bar");
    const auto safe = juce::Component::SafePointer<BackScratchEditor>(this);
    showEditMenu(menu, Control::phraseLock, [safe](int result) {
        if (!safe) return;
        if (result == 1) safe->scratchProcessor.setPhraseLocked(!safe->scratchProcessor.phraseLocked());
        else if (result == 2) safe->scratchProcessor.setPhraseDurationChoice(3);
        safe->repaint();
    });
}

void BackScratchEditor::chooseChoice(Control control)
{
    struct Spec { const char* title; const char* id; std::vector<juce::String> items; };
    const auto spec = [control]() -> Spec {
        if (control == Control::quantize) return {"ENGAGE SNAPS TO", "engageQuantize", {"Next 1/16", "Next 1/8", "Next beat", "Next half bar", "Next bar"}};
        if (control == Control::every) return {"PLAY THE PATTERN", "phraseEvery", {"Every phrase", "Every 2nd phrase", "Every 4th phrase", "Every 8th phrase"}};
        if (control == Control::lookback) return {"LOOK BACK", "lookback", {"Off", "1 beat", "1 bar", "2 bars", "4 bars"}};
        if (control == Control::chain) return {"SLOT CHAIN", "slotChain", {"Off (selected slot)", "A-B, one per phrase", "A-D, one per phrase", "A-H, one per phrase"}};
        if (control == Control::split) return {"SUB SAFE SPLIT", "subSplit", {"120 Hz", "160 Hz", "200 Hz (classic)", "300 Hz"}};
        return {"HISTORY", "", {"Automatic", "16 seconds", "32 seconds", "64 seconds", "128 seconds"}};
    }();
    juce::PopupMenu menu;
    menu.addSectionHeader(spec.title);
    const bool history = control == Control::history;
    const int current = history ? 0 : juce::roundToInt(scratchProcessor.parameterValue(spec.id));
    const int mode = scratchProcessor.historyMode();
    for (std::size_t index = 0; index < spec.items.size(); ++index) {
        const bool ticked = history ? std::array<int, 5>{0, 16, 32, 64, 128}[index] == mode : static_cast<int>(index) == current;
        menu.addItem(static_cast<int>(index) + 1, spec.items[index], true, ticked);
    }
    const auto safe = juce::Component::SafePointer<BackScratchEditor>(this);
    const juce::String id(spec.id);
    showEditMenu(menu, control, [safe, id, history](int result) {
        if (safe == nullptr || result < 1) return;
        if (history) safe->scratchProcessor.setHistoryMode(std::array<int, 5>{0, 16, 32, 64, 128}[static_cast<size_t>(std::clamp(result - 1, 0, 4))]);
        else safe->scratchProcessor.setChoice(id.toRawUTF8(), result - 1);
        safe->repaint();
    });
}

void BackScratchEditor::stepPreset(int direction)
{
    const auto& presets = bankPresets();
    const int factories = static_cast<int>(presets.size());
    std::vector<juce::File> users;
    for (const auto& folder : userPresetFolders()) users.insert(users.end(), folder.second.begin(), folder.second.end());
    const int count = factories + int(users.size());
    int current = -1;
    if (userPresetFile != juce::File() && (scratchProcessor.currentPresetName() == userPresetShownAs || scratchProcessor.selectedBankPreset() < 0)) {
        const auto found = std::find(users.begin(), users.end(), userPresetFile);
        if (found != users.end()) current = factories + int(std::distance(users.begin(), found));
    }
    if (current < 0) {
        current = scratchProcessor.selectedBankPreset();
        if (current < 0 || current >= factories) current = classicBankIndex(scratchProcessor.selectedFactoryPreset());
    }
    const int next = current < 0 ? (direction > 0 ? 0 : count - 1) : (current + direction + count) % count;
    if (next >= factories) loadUserPreset(users[size_t(next - factories)]);
    else {
        loadBankPreset(next);
        if (scratchProcessor.selectedSlot() > 0) showStatus("LOADED: " + juce::String(presets[size_t(next)].name));
    }
}

void BackScratchEditor::stepPresetFromKeys(int direction)
{
    // The plain arrow keys take exactly the previous / next keys' path. Not
    // during a drawing gesture or a bar drag, so a preset never replaces the
    // pattern under the pointer.
    if (editPreview || draggingBar != Control::none) return;
    stepPreset(direction);
    repaint();
}

void BackScratchEditor::loadBankPreset(int index)
{
    scratchProcessor.selectBankPreset(index);
    userPresetFile = juce::File();
    statusLine.clear();
}

void BackScratchEditor::loadUserPreset(const juce::File& file)
{
    const auto loaded = scratchProcessor.loadPreset(file);
    showStatus(loaded.failed() ? loaded.getErrorMessage() : "LOADED: " + file.getFileNameWithoutExtension(), loaded.failed());
    if (loaded.wasOk()) {
        userPresetFile = file;
        userPresetShownAs = scratchProcessor.currentPresetName();
    }
}

std::vector<BackScratchEditor::PresetChoice> BackScratchEditor::randomPresetChoices() const
{
    // Everything the browser offers (it has no filter): every factory folder,
    // Classic included, and every user folder. The preset on screen is left
    // out, and so is any preset of the same name elsewhere (a tuned Bass entry
    // and its Classic original), so each press visibly changes the preset.
    const auto shown = scratchProcessor.currentPresetName();
    const int current = scratchProcessor.selectedBankPreset();
    std::vector<PresetChoice> choices;
    const auto& bank = bankPresets();
    for (std::size_t index = 0; index < bank.size(); ++index)
        if (static_cast<int>(index) != current && juce::String(bank[index].name) != shown)
            choices.push_back({static_cast<int>(index), {}});
    for (const auto& folder : userPresetFolders())
        for (const auto& file : folder.second)
            if (file.getFileNameWithoutExtension() != shown && !(file == userPresetFile && shown == userPresetShownAs))
                choices.push_back({-1, file});
    return choices;
}

void BackScratchEditor::loadRandomPreset()
{
    const auto choices = randomPresetChoices();
    if (choices.empty()) return;
    const auto& choice = choices[static_cast<std::size_t>(presetRandom.nextInt(static_cast<int>(choices.size())))];
    if (choice.bank < 0) {
        loadUserPreset(choice.file);
    } else {
        loadBankPreset(choice.bank);
        // Into a slot the name field keeps saying "Slot B", so say what landed there.
        if (scratchProcessor.selectedSlot() > 0)
            showStatus("LOADED: " + juce::String(bankPresets()[static_cast<std::size_t>(choice.bank)].name));
    }
}

void BackScratchEditor::closeEditMenu()
{
    ++menuGeneration;
    if (editMenu != nullptr) {
        // Menus complete asynchronously. Detach this editor's look-and-feel
        // before it can be destroyed, and dismiss only our own popup.
        editMenu->setLookAndFeel(nullptr);
        editMenu->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
        editMenu = nullptr;
    }
}

void BackScratchEditor::showEditMenu(juce::PopupMenu& menu, Control control, std::function<void(int)> chosen)
{
    closeEditMenu();
    const auto generation = menuGeneration;
    const auto bounds = (control == Control::none ? rectangle(graphHover.x, graphHover.y, 2, 2) : controlBounds(control))
        .transformedBy(designToEditor());
    const auto target = localAreaToGlobal(bounds.toNearestInt());
    // JUCE's popup placement dereferences the display even for an embedded
    // menu. Plugin scanners may create an editor without a window server.
    if (juce::Desktop::getInstance().getDisplays().getDisplayForPoint(target.getCentre().toFloat()) == nullptr)
        return;
    menu.setLookAndFeel(knobLookAndFeel.get());
    const auto safe = juce::Component::SafePointer<BackScratchEditor>(this);
    auto* previousModal = juce::Component::getCurrentlyModalComponent();
    menu.showMenuAsync(vfd::ui::menuOptions(*this)
        .withTargetScreenArea(target).withMaximumNumColumns(1),
        [safe, generation, chosen = std::move(chosen)](int result) {
            if (safe == nullptr || generation != safe->menuGeneration) return;
            safe->editMenu = nullptr;
            if (result > 0) chosen(result);
        });
    auto* popup = juce::Component::getCurrentlyModalComponent();
    editMenu = popup != previousModal ? popup : nullptr;
    if (editMenu != nullptr)
        editMenu->setName(control == Control::drawOptions ? "Scratch drawing tools"
                          : control == Control::shapes ? "Scratch starting shapes"
                          : control == Control::none ? "Editor size" : "Screen menu");
}

void BackScratchEditor::chooseDrawMode()
{
    juce::PopupMenu menu;
    const std::array<const char*, 3> titles {"Free Draw", "Line", "Curve"};
    const std::array<const char*, 3> details {"Follow your hand", "One straight ramp", "One smooth sweep"};
    for (int mode = 0; mode < 3; ++mode)
        menu.addCustomItem(mode + 1, std::make_unique<EditMenuRow>(titles[static_cast<size_t>(mode)],
            details[static_cast<size_t>(mode)], mode, std::nullopt, static_cast<int>(drawMode) == mode, regularTypeface),
            nullptr, titles[static_cast<size_t>(mode)]);
    // Rolls: drag across the graph to repeat the slice where you pressed.
    struct RollItem { int id; const char* title; const char* detail; int rate; RollStyle style; };
    static constexpr std::array<RollItem, 7> rolls {{
        {11, "Roll 1/8", "Repeat eighth notes", 0, RollStyle::repeat},
        {12, "Roll 1/16", "Repeat sixteenths", 1, RollStyle::repeat},
        {13, "Roll 1/32", "Repeat thirty-seconds", 2, RollStyle::repeat},
        {14, "Roll 1/16 Triplet", "Repeat sixteenth triplets", 3, RollStyle::repeat},
        {15, "Accelerating Roll", "1/8, then 1/16, then 1/32", 0, RollStyle::accelerate},
        {16, "Reverse Roll", "The slice repeats backwards", 1, RollStyle::reverse},
        {17, "Chopped Roll", "Sixteenths with a gap", 1, RollStyle::chopped}}};
    menu.addSeparator();
    for (const auto& roll : rolls) {
        PhraseBuilder preview;
        const double grain = std::array<double, 4>{0.125, 0.0625, 0.03125, 1.0 / 24.0}[static_cast<size_t>(roll.rate)];
        if (roll.style == RollStyle::accelerate) preview.accelerate(0.25, 1.0, {grain, grain * 0.5, grain * 0.25});
        else if (roll.style == RollStyle::reverse) preview.reverseRoll(0.25, 1.0, grain);
        else preview.roll(0.25, 1.0, grain, roll.style == RollStyle::chopped ? 0.35 : 0.0);
        const bool selected = drawMode == DrawMode::roll && rollRate == roll.rate && rollStyle == roll.style;
        menu.addCustomItem(roll.id, std::make_unique<EditMenuRow>(roll.title, roll.detail, -1, preview.finish(), selected, regularTypeface),
                           nullptr, roll.title);
    }
    menu.addSeparator();
    menu.addItem(31, "Snap to grid (Line, Curve, Roll)", true, scratchProcessor.snapToGrid());
    const auto safe = juce::Component::SafePointer<BackScratchEditor>(this);
    showEditMenu(menu, Control::drawOptions, [safe](int result) {
        if (safe == nullptr) return;
        if (result == 31) {
            safe->scratchProcessor.setSnapToGrid(!safe->scratchProcessor.snapToGrid());
        } else if (result >= 1 && result <= 3) {
            safe->drawMode = static_cast<DrawMode>(result - 1);
            safe->editTool = Control::pencil;
        } else {
            for (const auto& roll : rolls) {
                if (roll.id != result) continue;
                safe->drawMode = DrawMode::roll;
                safe->rollRate = roll.rate;
                safe->rollStyle = roll.style;
                safe->editTool = Control::pencil;
            }
        }
        safe->statusLine.clear();
        safe->repaint();
    });
}

void BackScratchEditor::chooseScratchShape()
{
    juce::PopupMenu menu;
    menu.addSectionHeader("SCRATCH STARTERS");
    const auto pattern = scratchProcessor.currentPattern();
    for (int shape = 0; shape < scratchShapeCount; ++shape)
        menu.addCustomItem(shape + 1, std::make_unique<EditMenuRow>(scratchShapeName(shape), "", -1,
            makeScratchShape(pattern, shape), false, regularTypeface), nullptr, scratchShapeName(shape));
    const auto safe = juce::Component::SafePointer<BackScratchEditor>(this);
    showEditMenu(menu, Control::shapes, [safe](int result) {
        if (safe == nullptr || result < 1 || result > scratchShapeCount) return;
        const auto candidate = makeScratchShape(safe->scratchProcessor.currentPattern(), result - 1);
        if (!validateEditedPattern(candidate) || !safe->scratchProcessor.beginPatternEdit()) return;
        if (safe->scratchProcessor.previewPatternEdit(candidate)) {
            safe->scratchProcessor.commitPatternEdit();
            safe->editTool = Control::pencil;
            safe->drawMode = DrawMode::free;
            safe->showStatus(juce::String(scratchShapeName(result - 1)).toUpperCase());
        } else safe->scratchProcessor.cancelPatternEdit();
        safe->repaint();
    });
}

void BackScratchEditor::addUserPresets(juce::PopupMenu& menu, std::vector<juce::File>& files)
{
    struct Folder {
        juce::String name;
        std::vector<Folder> children;
        std::vector<juce::File> files;
    };
    Folder tree;
    for (const auto& [path, presets] : userPresetFolders()) {
        auto* folder = &tree;
        for (const auto& part : juce::StringArray::fromTokens(path, "/", "")) {
            auto child = std::find_if(folder->children.begin(), folder->children.end(), [&](const auto& f) { return f.name == part; });
            if (child == folder->children.end()) { folder->children.push_back({part, {}, {}}); child = std::prev(folder->children.end()); }
            folder = &*child;
        }
        folder->files.insert(folder->files.end(), presets.begin(), presets.end());
    }
    std::function<juce::PopupMenu(const Folder&)> build = [&](const Folder& folder) {
        juce::PopupMenu group;
        for (const auto& child : folder.children) group.addSubMenu(child.name, build(child));
        for (const auto& file : folder.files) {
            files.push_back(file);
            group.addItem(10000 + int(files.size()) - 1, file.getFileNameWithoutExtension(), true, file == userPresetFile);
        }
        return group;
    };
    menu = build(tree);
    if (tree.children.empty()) menu.addItem(-1, "No saved presets yet", false);
}

void BackScratchEditor::chooseFactoryPreset()
{
    juce::PopupMenu menu;
    const int slot = scratchProcessor.selectedSlot();
    if (slot > 0)
        menu.addSectionHeader("LOADS INTO SLOT " + juce::String::charToString(static_cast<juce::juce_wchar>('A' + slot)));
    const auto& presets = bankPresets();
    const int selected = scratchProcessor.selectedBankPreset();
    // Folders in browser order; "Classic/Bass" style names become submenus.
    std::vector<std::pair<juce::String, juce::PopupMenu>> groups;
    juce::PopupMenu classic;
    bool classicSelected = false;
    for (const auto& folderName : bankFolders()) {
        juce::PopupMenu group;
        bool containsSelection = false;
        for (std::size_t index = 0; index < presets.size(); ++index) {
            if (presets[index].folder != folderName) continue;
            const bool ticked = static_cast<int>(index) == selected;
            group.addItem(static_cast<int>(index) + 1, presets[index].name, true, ticked);
            containsSelection = containsSelection || ticked;
        }
        const juce::String folder(folderName);
        if (folder.startsWith("Classic/")) {
            classic.addSubMenu(folder.fromFirstOccurrenceOf("/", false, false), std::move(group), true, juce::Image(), containsSelection);
            classicSelected = classicSelected || containsSelection;
        } else {
            menu.addSubMenu(folder, std::move(group), true, juce::Image(), containsSelection);
        }
    }
    menu.addSeparator();
    menu.addSubMenu("Classic (0.10 originals)", std::move(classic), true, juce::Image(), classicSelected);
    menuFiles.clear();
    juce::PopupMenu user;
    addUserPresets(user, menuFiles);
    menu.addSubMenu("USER", std::move(user));
    menu.addSeparator();
    menu.addItem(9001, "Save preset...");
    menu.addItem(9002, "Show presets folder");
    auto safe = juce::Component::SafePointer<BackScratchEditor>(this);
    showEditMenu(menu, Control::presets, [safe](int result) {
        if (!safe) return;
        if (result == 9001) safe->choosePresetFile(true);
        else if (result == 9002) vfd::ui::revealPresetFolder(BackScratchProcessor::userPresetRoot());
        else if (result >= 10000) {
            const auto index = static_cast<std::size_t>(result - 10000);
            if (index < safe->menuFiles.size()) safe->loadUserPreset(safe->menuFiles[index]);
        } else if (result > 0) safe->loadBankPreset(result - 1);
        safe->repaint();
    });
    if (editMenu) editMenu->setName("Preset browser");
}

void BackScratchEditor::saveToFolder(const juce::File& folder)
{
    if (saveWindow) { saveWindow->toFront(true); return; }
    if (fileChooser) return;
    const auto safe = juce::Component::SafePointer<BackScratchEditor>(this);
    const auto root = BackScratchProcessor::userPresetRoot();
    const auto makeBackend = [safe, root](const juce::String& relative) -> vfd::ui::SaveBackend {
        return auditUi::presetBackend(root, relative, [safe](const juce::String& candidate) {
            if (!safe) return juce::MemoryBlock();
            const auto xml = safe->scratchProcessor.presetXml(juce::File::createLegalFileName(candidate));
            return auditUi::presetBytes(xml.get());
        });
    };
    const auto relative = folder == root ? juce::String() : folder.getRelativePathFrom(root);
    saveWindow = typeRestore::showPresetSave(makeBackend(relative), scratchProcessor.currentPresetName(),
        [safe](const juce::String& actualName) {
            if (!safe) return;
            auto* panel = safe->saveWindow ? dynamic_cast<typeRestore::PresetSavePanel*>(safe->saveWindow->getContentComponent()) : nullptr;
            const auto relativeFolder = panel ? panel->folderEditor().getText().trim() : juce::String();
            const auto root = BackScratchProcessor::userPresetRoot();
            const auto folder = relativeFolder.isEmpty() ? root : root.getChildFile(relativeFolder);
            safe->scratchProcessor.presetSaved(juce::File::createLegalFileName(actualName));
            safe->userPresetFile = folder.getChildFile(juce::File::createLegalFileName(actualName) + ".backscratch");
            safe->userPresetShownAs = safe->scratchProcessor.currentPresetName();
            safe->showStatus("SAVED: " + actualName);
        }, regularTypeface, static_cast<float>(getWidth()) / editorWidth);
    if (saveWindow) if (auto* panel = dynamic_cast<typeRestore::PresetSavePanel*>(saveWindow->getContentComponent())) {
        panel->setFolderField(relative, makeBackend);
        panel->folderEditor().setTextToShowWhenEmpty("Folder inside USER (optional)", vfd::ui::screenText(cream, deep));
        panel->folderEditor().setTooltip("Choose a folder inside USER. Leave blank to save in USER itself.");
        panel->nameEditor().setTextToShowWhenEmpty("Preset name", vfd::ui::screenText(cream, deep));
    }
}

void BackScratchEditor::choosePresetFile(bool save)
{
    if (fileChooser != nullptr || saveWindow != nullptr) return;
    const auto root = BackScratchProcessor::userPresetRoot();
    juce::PopupMenu menu;
    menuFiles.clear();
    std::vector<juce::File> folders;
    if (save) {
        menu.addSectionHeader("SAVE TO FOLDER");
        auto existing = root.findChildFiles(juce::File::findDirectories, false);
        std::sort(existing.begin(), existing.end(), [](const juce::File& a, const juce::File& b) {
            return a.getFileName().compareNatural(b.getFileName()) < 0; });
        for (const auto& folder : existing) {
            folders.push_back(folder);
            menu.addItem(static_cast<int>(folders.size()), folder.getFileName());
        }
        if (folders.empty()) {
            folders.push_back(root.getChildFile("My Presets"));
            menu.addItem(1, "My Presets");
        }
        menu.addSeparator();
        menu.addItem(900, "New folder...");
    } else {
        menu.addSectionHeader("USER PRESETS");
        addUserPresets(menu, menuFiles);
        menu.addSeparator();
        menu.addItem(901, "Browse files...");
    }
    const auto safe = juce::Component::SafePointer<BackScratchEditor>(this);
    showEditMenu(menu, save ? Control::save : Control::load, [safe, folders, root](int result) {
        if (safe == nullptr) return;
        if (result >= 10000) {
            const auto index = static_cast<std::size_t>(result - 10000);
            if (index >= safe->menuFiles.size()) return;
            safe->loadUserPreset(safe->menuFiles[index]);
        } else if (result == 900 || (result >= 1 && result <= static_cast<int>(folders.size()))) {
            const auto folder = result == 900 ? root : folders[static_cast<std::size_t>(result - 1)];
            safe->saveToFolder(folder);
        } else if (result == 901) {
            safe->fileChooser = std::make_unique<juce::FileChooser>("Load BACK-SCRATCH preset",
                root.isDirectory() ? root : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.backscratch", true);
            safe->fileChooser->launchAsync(juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::openMode,
                [safe](const juce::FileChooser& chooser) {
                    if (safe == nullptr) return;
                    const auto file = chooser.getResult();
                    if (file != juce::File()) {
                        safe->loadUserPreset(file);
                        safe->repaint();
                    }
                    juce::MessageManager::callAsync([safe] { if (safe != nullptr) safe->fileChooser.reset(); });
                });
        }
        safe->repaint();
    });
}

bool BackScratchEditor::keyPressed(const juce::KeyPress& key)
{
    // Every key belongs to the host (space, Return, Tab, letters, Cmd-Z and
    // every other shortcut); hostKeys handles the plain arrows before this.
    // Escape is used only when it cancels something here: an open menu, a
    // held key or bar, a drawing gesture, or the armed drawing tool.
    if (fileChooser != nullptr || key.getModifiers().isAnyModifierKeyDown()
        || key.getKeyCode() != juce::KeyPress::escapeKey)
        return false;
    const bool cancels = editMenu != nullptr || pressed != Control::none || draggingBar != Control::none
        || editPreview.has_value() || (editTool != Control::none && !performPage);
    if (cancels) {
        closeEditMenu();
        if (draggingBar != Control::none) {
            if (const auto bar = barFor(draggingBar)) {
                scratchProcessor.setHostParameter(bar->id, barStartValue);
                if (auto* parameter = scratchProcessor.parameters().getParameter(bar->id)) parameter->endChangeGesture();
            }
            draggingBar = Control::none;
        }
        finishGridGesture(false);
        pressed = Control::none;
        editTool = Control::none;
        setMouseCursor(juce::MouseCursor::NormalCursor);
        repaint();
        return true;
    }
    return false;
}

juce::String BackScratchEditor::getTooltip()
{
    switch (hovered) {
        case Control::pencil: return "Draw with the selected tool. The small arrow chooses Free Draw, Line, Curve or a Roll. Click again to stop editing.";
        case Control::drawOptions: return "Free Draw, Line, Curve, Rolls (drag across to repeat a slice) and grid snap.";
        case Control::shapes: return "Start from a scratch, roll or tape-stop shape, then draw over any part. Keeps your length and shift; one click to undo.";
        case Control::pagePattern: return "Show the pattern graph and drawing tools.";
        case Control::pagePerform: return "Show the performance controls: Engage, Play Every, slots, Mix, Depth and more.";
        case Control::engage: return "Start or stop the pattern. The change waits for the next snap point and blends in or out without a click.";
        case Control::quantize: return "Where Engage takes effect: the next 1/16, 1/8, quarter note, half note or bar.";
        case Control::retrigger: return "When on, engaging restarts the pattern from its beginning instead of following song position.";
        case Control::every: return "Play the pattern on every phrase, or only on every 2nd, 4th or 8th phrase (a fill at the end of each group).";
        case Control::lookback: return "Scratch audio from earlier: 1 beat to 4 bars back. Great for answering the previous phrase.";
        case Control::mix: return "Blend between the dry track and the scratched sound. Drag sideways; Shift for fine; double-click for 100%.";
        case Control::depth: return "Scale every stroke: shallower below 100%, deeper and faster (up to 4x) above. Double-click for 100%.";
        case Control::output: return "Output level of the effect, -12 to +12 dB. Bypass stays at unity. Double-click for 0 dB.";
        case Control::slotA: case Control::slotB: case Control::slotC: case Control::slotD:
        case Control::slotE: case Control::slotF: case Control::slotG: case Control::slotH:
            return "Pattern slots. Click to select and edit a slot; presets and Randomize load into it. Right-click to copy or clear.";
        case Control::chain: return "Step through slots A-B, A-D or A-H, one slot per phrase.";
        case Control::split: return "Where SUB SAFE divides the sound: 120, 160, 200 (classic) or 300 Hz. The latency stays the same.";
        case Control::history: return "How much past audio is kept. Automatic grows with your pattern; fixed lengths use a set amount of memory.";
        case Control::eraser: return "Erase: drag over cells to restore the original audio. Click again to stop editing.";
        case Control::undo: return scratchProcessor.canUndoPatternEdit() ? "Undo the last drawing or erasing gesture." : "Nothing to undo yet.";
        case Control::redo: return scratchProcessor.canRedoPatternEdit() ? "Redo the last undone gesture." : "Nothing to redo yet.";
        case Control::dotted: return "Dotted length: 1.5 times the knob value. Click again for straight timing.";
        case Control::triplet: return "Triplet length: two thirds of the knob value. Click again for straight timing.";
        case Control::shiftLeft: return "Shift the whole pattern left by one grid cell. It wraps across the edges.";
        case Control::shiftRight: return "Shift the whole pattern right by one grid cell. It wraps across the edges.";
        case Control::phraseLock: return "Keep this length and timing through new patterns and preset changes.";
        case Control::randomize: return "Create a new scratch pattern.";
        case Control::keepSub: return "Preserve the original sub when on. Scratch the full signal when off.";
        case Control::previous: return "Previous preset in the browser.";
        case Control::next: return "Next preset in the browser.";
        case Control::randomPreset:
            return scratchProcessor.selectedSlot() > 0
                ? "Load a random preset into slot " + juce::String::charToString(static_cast<juce::juce_wchar>('A' + scratchProcessor.selectedSlot())) + "."
                : juce::String("Jump to a random preset in the browser, factory or your own. Randomize makes a new pattern instead.");
        case Control::presets: {
            const auto index = scratchProcessor.selectedBankPreset();
            const auto folder = scratchProcessor.isGenerated() ? juce::String("Generated patterns") : index >= 0 && index < int(bankPresets().size()) ? juce::String(bankPresets()[size_t(index)].folder)
                : userPresetFile != juce::File() ? "USER / " + userPresetFile.getParentDirectory().getFileName() : "Patterns";
            return vfd::ui::presetTooltip(scratchProcessor.currentPresetName(), folder);
        }
        case Control::save: return "Save this pattern and its settings into a preset folder.";
        case Control::load: return "Load one of your presets, or browse for a file.";
        case Control::none: {
            if (statusLine.isNotEmpty() && statusBounds(performPage, true).contains(graphHover)) return statusLine;
            if (graphHovered && editTool == Control::pencil)
                return drawMode == DrawMode::free ? "Draw freely along the timeline. Small hand wobbles are smoothed. Escape cancels."
                    : drawMode == DrawMode::line ? "Drag between two points to draw a straight ramp. Escape cancels."
                    : drawMode == DrawMode::curve ? "Drag between two points to draw a smooth sweep. Escape cancels."
                    : "Press where the roll starts and drag across. Each pass repeats the slice you pressed. Escape cancels.";
            if (graphHovered && editTool == Control::eraser)
                return "Drag across cells to restore the original audio. Escape cancels.";
            const auto display = scratchProcessor.displayState();
            if (display.playing && display.scratchActive && !display.historyReady)
                return "LIVE INPUT: this gesture needs earlier audio. The original input plays until that audio is available.";
            break;
        }
        case Control::phraseDuration: break;
    }
    return {};
}

} // namespace backScratch
