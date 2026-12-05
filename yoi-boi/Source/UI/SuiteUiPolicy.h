#pragma once
#include "VfdUiKit.h"
namespace yoiboi::ui {
// Typography and header geometry in the original 1080 px artwork coordinates.
inline constexpr float macroValuePx = 17.0f, stripValuePx = 17.0f, modValuePx = 15.0f;
// BEFORE MOD inherited JUCE's plain 15 px sans label (~9 px capitals), not Chakra.
inline juce::Font modValueFont() {
    return juce::Font(juce::FontOptions(modValuePx).withMetricsKind(juce::TypefaceMetricsKind::portable));
}
inline constexpr float heroNamePx = 42.0f, compactNamePx = 17.0f, libraryTitlePx = 15.0f;
inline constexpr float bounceCaptionPx = 19.0f; // ~10.2 px visible capitals at 100%, never fitted down
inline constexpr int libraryRowHeight = 27;
inline juce::Rectangle<int> shapeLockBounds() { return {638, 137, 130, 27}; }
inline juce::Rectangle<int> shapeSourceBounds() { return {611, 164, 154, 15}; }
inline juce::Rectangle<int> playPromptBounds() { return {440, 138, 327, 11}; }
inline juce::Rectangle<int> favoriteBounds(int page) { return {page == 3 ? 738 : 582, page == 1 || page == 2 ? 144 : 151, 27, 27}; }
inline juce::Rectangle<int> macroLockBounds(int width) { return {width - 31, -5, 32, 32}; }
// BEFORE's closed 12 px body and full-height shackle, without an unlocked glyph or tile.
inline juce::Path macroLockGlyph() {
    juce::Path glyph, shackle, stroke;
    glyph.addRoundedRectangle(10, 15, 12, 10, 2);
    shackle.startNewSubPath(12, 16); shackle.lineTo(12, 11);
    shackle.cubicTo(12, 4, 20, 4, 20, 11); shackle.lineTo(20, 16);
    juce::PathStrokeType(2.2f).createStrokedPath(stroke, shackle);
    glyph.addPath(stroke);
    return glyph;
}
inline juce::Rectangle<int> modRoutingNoteBounds() { return {537, 339, 230, 13}; }
inline juce::Rectangle<int> bounceViewportBounds() { return {253, 201, 300, 136}; }
inline constexpr int bounceTileWidth = 145, bounceTileHeight = 34, bounceFirstLineInset = 70;
inline juce::Rectangle<int> bounceTileBounds(int index) {
    return {(index % 2) * 146, (index / 2) * bounceTileHeight, bounceTileWidth, bounceTileHeight};
}
inline juce::Rectangle<int> bounceStatusBounds(int line) { return {587, 331 + line * 13, 180, 13}; }
inline juce::Rectangle<int> modBurstBounds() { return {613, 259, 83, 27}; }
inline juce::Rectangle<int> modLevelBounds() { return {704, 259, 67, 27}; }
inline juce::Rectangle<int> modPitchBounds() { return {273, 311, 80, 27}; }
inline juce::Rectangle<int> modPitchTimeBounds() { return {361, 311, 70, 27}; }
inline juce::Rectangle<float> captionInk(const juce::Font& face, const juce::String& text) {
    juce::GlyphArrangement glyphs; glyphs.addLineOfText(face, text, 0, 0);
    juce::Path outlines; glyphs.createPath(outlines); return outlines.getBounds();
}
struct BounceCaptionLayout { std::array<float, 2> baselines; float firstCentre; };
inline BounceCaptionLayout bounceCaptionLayout(const juce::Font& face, const std::array<juce::String, 2>& lines, float height) {
    const auto first = captionInk(face, lines[0].isEmpty() ? juce::String("00") : lines[0]);
    const auto second = captionInk(face, lines[1]);
    const float gap = second.isEmpty() ? 0.f : 1.f;
    const float top = (height - first.getHeight() - gap - second.getHeight()) * .5f;
    return {{{top - first.getY(), top + first.getHeight() + gap - second.getY()}}, top + first.getHeight() * .5f};
}
// Wrap only between words. Only the second line may end in an ellipsis.
inline std::array<juce::String, 2> bounceCaptionLines(const juce::String& name, const juce::Font& face,
                                                   float firstWidth, float secondWidth) {
    juce::StringArray words; words.addTokens(name.toUpperCase(), false);
    std::array<juce::String, 2> lines;
    int next = 0;
    const auto width = [&face](const juce::String& s) { return juce::GlyphArrangement::getStringWidth(face, s); };
    while (next < words.size()) {
        const auto candidate = lines[0].isEmpty() ? words[next] : lines[0] + " " + words[next];
        if (width(candidate) > firstWidth) break;
        lines[0] = candidate; ++next;
    }
    const auto remainder = words.joinIntoString(" ", next, -1);
    if (width(remainder) <= secondWidth) { lines[1] = remainder; return lines; }
    while (next < words.size()) {
        const auto candidate = lines[1].isEmpty() ? words[next] : lines[1] + " " + words[next];
        if (width(candidate + "...") > secondWidth) break;
        lines[1] = candidate; ++next;
    }
    // A single overlong word has no wrapping point; shorten it only on line two.
    if (lines[1].isEmpty() && next < words.size()) {
        lines[1] = words[next];
        while (lines[1].isNotEmpty() && width(lines[1] + "...") > secondWidth)
            lines[1] = lines[1].dropLastCharacters(1);
    }
    lines[1] += "...";
    return lines;
}
// Reserve the edited marker and page suffix before shortening only the displayed name.
inline juce::String modPresetHeading(const juce::String& name, bool dirty, const juce::Font& face, float width) {
    const juce::String suffix = dirty ? " * / MOD" : " / MOD";
    auto title = name.toUpperCase();
    if (juce::GlyphArrangement::getStringWidth(face, title + suffix) <= width) return title + suffix;
    while (title.isNotEmpty() && juce::GlyphArrangement::getStringWidth(face, title + "..." + suffix) > width)
        title = title.dropLastCharacters(1);
    return title.trimEnd() + "..." + suffix;
}
inline bool heroPresetPage(int page) noexcept { return page == 0 || page == 1; }
inline vfd::ui::PresetRow presetLayout(int page) {
    auto row = vfd::ui::presetRow({96, 102, 681, 295});
    // Leave room for the category above and generation/compare controls beside the hero.
    row.name = heroPresetPage(page) ? juce::Rectangle<int>(103, 132, 330, 38)
                                    : juce::Rectangle<int>(104, 116, page == 3 ? 330 : 480, 27);
    row.fits = true;
    return row;
}
// Display policy only. None of these decisions write parameters or touch the engine.
struct ModVisibility {
    bool syncedTalk, meterBars, pitchTime, consonantLevel;
};
inline ModVisibility modVisibility(int talkMode, bool lengthSync, int lengthDivision,
                                   float pitchEnvelope, int consonant) noexcept {
    const bool synced = talkMode == 1;
    // Pitch displays/steps in 0.1 semitones. A normalized zero round-trip can
    // leave a few float ULPs; those still display as 0.0 and must hide TIME.
    // This is display policy only: never snap or write the stored parameter.
    return { synced, synced || (lengthSync && lengthDivision >= 4),
             std::abs(pitchEnvelope) >= 0.05f, consonant != 0 };
}
inline float settledMeter(float peak, float previous) noexcept {
    const float value = std::max(peak, previous * .84f);
    return value < .0001f ? 0.0f : value;
}
} // namespace yoiboi::ui
