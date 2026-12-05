#pragma once
#include "BackScratchEditor.h"
#include "TypeRestoreStyle.h"
#include "TypeRestoreTooltip.h"
#include "BinaryData.h"
#include <array>
#include <cmath>

namespace backScratch::presetRowLayoutTests {
// Pure geometry and embedded-font metrics: no editor, peer, GUI initialiser,
// snapshot or audio device. Exercise the restored hero and the retained actions.
template <typename Check>
inline void run(const Check& check)
{
    using C = BackScratchEditor::Control;
    constexpr std::array controls {C::presets, C::randomPreset, C::previous, C::next, C::save};
    const auto near = [](float a, float b) { return std::abs(a - b) < .001f; };
    const auto name = typeRestore::presetName();
    const auto dropdown = typeRestore::presetDropdown();
    const auto lock = BackScratchEditor::controlBounds(C::phraseLock);
    const auto dotted = BackScratchEditor::controlBounds(C::dotted);
    check(near(lock.getX(), 569) && near(lock.getY(), 651)
              && near(lock.getWidth(), 44) && near(lock.getHeight(), 44),
          "LENGTH lock retains BEFORE's plated key seat and size");
    check(lock.getX() > BackScratchEditor::controlBounds(C::phraseDuration).getRight()
              && lock.getRight() < dotted.getX() && near(lock.getCentreY(), dotted.getCentreY()),
          "lock clears the knob and shares the DOTTED key row on both pages");
    check(near(name.getX(), 229) && near(name.getY(), 241) && near(typeRestore::presetHeight, 38),
          "preset hero retains BEFORE origin and 38-unit height");
    check(BackScratchEditor::statusBounds(false, true).getBottom() < name.getY()
              && BackScratchEditor::statusBounds(true, true).getBottom() < name.getY(),
          "category and two-line status clear the hero on both pages");
    check(BackScratchEditor::controlBounds(C::presets).contains(name)
              && BackScratchEditor::controlBounds(C::presets).contains(dropdown)
              && name.getRight() < dropdown.getX(),
          "hero and dropdown have separate space within the preset hit target");
    for (const float scale : BackScratchEditor::sizeChoices) {
        std::array<juce::Rectangle<float>, controls.size()> row;
        const auto transform = juce::AffineTransform::scale(auditUi::artToEditor * scale);
        const float minimum = scale < 1.0f ? 24.0f : 27.0f * scale;
        for (size_t i = 0; i < controls.size(); ++i) {
            row[i] = BackScratchEditor::controlBounds(controls[i]).transformedBy(transform);
            check(row[i].getWidth() >= minimum && row[i].getHeight() >= minimum,
                  "restored preset cells keep minimum targets at every editor size");
            if (i > 0) {
                check(near(row[i].getHeight(), 47 * auditUi::artToEditor * scale)
                          && near(row[i].getCentreY(), name.transformedBy(transform).getCentreY() + 4.5f * auditUi::artToEditor * scale),
                      "preset action keys retain BEFORE 47-unit caps beside the hero");
                check(near(row[i].getX() - row[i - 1].getRight(), 9 * auditUi::artToEditor * scale),
                      "preset actions keep even BEFORE 9-unit gaps without overlap");
            }
        }
        for (const size_t i : {size_t(2), size_t(3)})
            check(near(row[i].getWidth(), row[1].getWidth()),
                  "shuffle and both arrows retain matching cap widths");
        check(typeRestore::infoKey().transformedBy(transform).getHeight() >= 27 * scale,
              "restored molded INFO key retains the audit minimum target");
    }
    const auto face = juce::Typeface::createSystemTypefaceFor(BinaryData::ChakraPetchSemiBold_ttf,
                                                             BinaryData::ChakraPetchSemiBold_ttfSize);
    const auto italic = juce::Typeface::createSystemTypefaceFor(BinaryData::ChakraPetchBoldItalic_ttf,
                                                               BinaryData::ChakraPetchBoldItalic_ttfSize);
    // Exercise the production tooltip virtual method without a Component,
    // native tooltip window, GUI initialiser or rendered image.
    typeRestore::TooltipLookAndFeel tooltip(juce::Colour(0xff160a0d), juce::Colour(0xffb3edf2), face);
    juce::LookAndFeel& tooltipLook = tooltip;
    const juce::String tipText("Drag sideways. Shift makes each new movement ten times finer.");
    const juce::Rectangle<int> desktop(0, 0, 2000, 2000);
    const auto baseTip = tooltipLook.getTooltipBounds(tipText, {}, desktop);
    check(baseTip.getWidth() == 321 && baseTip.getHeight() == 29,
          "100% tooltip keeps the supplied single-line presentation");
    for (const float scale : BackScratchEditor::sizeChoices) {
        tooltip.setTooltipScale(scale);
        const auto tip = tooltipLook.getTooltipBounds(tipText, {}, desktop);
        check(std::abs(tip.getWidth() - baseTip.getWidth() * scale) <= 1
                  && std::abs(tip.getHeight() - baseTip.getHeight() * scale) <= 1,
              "native tooltip width and height follow every editor size on both pages");
        check(tip.getHeight() <= std::ceil(32 * scale),
              "single-line tooltip has only scaled text height and padding");
        const auto multiline = tooltipLook.getTooltipBounds("BASS / USER\nA complete preset name", {}, desktop);
        check(multiline.getHeight() > tip.getHeight(), "explicit two-line preset tooltip retains both lines");
        const auto wrapped = tooltipLook.getTooltipBounds(tipText + " " + tipText, {}, desktop);
        check(wrapped.getHeight() > tip.getHeight() && wrapped.getWidth() <= std::ceil(380 * scale),
              "long tooltip wraps at the scaled width");
        check(desktop.contains(tooltipLook.getTooltipBounds(tipText, {1999, 1999}, desktop)),
              "scaled native tooltip remains within the desktop at its edge");
    }
    tooltip.setTooltipScale(1.0f);
    check(tooltipLook.getTooltipBounds(tipText, {}, desktop) == baseTip,
          "tooltip scaling does not accumulate when returning to 100%");
    const auto fits = [&](const juce::String& text, float height, float width) {
        const auto font = typeRestore::font(face, height);
        check(font.getTypefacePtr() == face, "numbers use the embedded Chakra Petch face");
        const auto measured = juce::GlyphArrangement::getStringWidth(font, text);
        if (measured > width) std::cerr << "Type fit: " << text << " at " << height << " needs " << measured << ", available " << width << '\n';
        check(measured <= width, "complete readout fits its plate at BEFORE size without squeezing");
        check(font.getHeight() * auditUi::artToEditor >= 10,
              "screen text never falls below 10 px at 100 percent");
    };
    check(juce::GlyphArrangement::getStringWidth(typeRestore::font(italic, 38), "Sub Tug") < name.getWidth(),
          "Sub Tug fits as a full-size bold italic hero");
    for (int duration = 0; duration < BackScratchProcessor::phraseDurationCount; ++duration)
        for (int timing = 0; timing < 3; ++timing) {
            const auto text = BackScratchProcessor::durationLabel(duration, timing).toUpperCase();
            check(!text.contains("  "), "duration formatting uses single spaces");
            fits(text, 26, 254); // centred under LENGTH
            fits(text, 18, 183); // on PHRASE's line
        }
    for (const auto* text : {"120 BPM", "999 BPM"}) fits(text, 18, 145);
    for (const auto* text : {"0%", "100%", "200%", "-12.0 dB", "0.0 dB", "+12.0 dB"}) fits(text, 19, 100);
    for (const auto* text : {"1/16", "1 BAR", "EVERY 8TH", "LOOK BACK", "120 Hz", "300 Hz", "AUTO 128 s"})
        fits(text, 19, 96);
    for (const auto* text : {"PATTERN", "PERFORM", "PHRASE", "HISTORY", "SUB SPLIT"}) fits(text, 15, 89);
    for (const auto* text : {"SNAPS IN", "SNAPS OUT", "PLAYING", "STANDBY"}) fits(text, 14, 106);
    for (const auto* text : {"Save", "Cancel"}) fits(text, 14, 65);
    fits("SHAPES", 16, 74); fits("CURVE", 16, 67); fits("TRIPLET", 17, 86);
}
}
