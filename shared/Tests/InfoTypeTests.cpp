// Font metrics only: no GUI initialiser, component, window, event loop or audio device.
#include "VfdUiKit.h"
#include <iostream>

int main()
{
    int checks = 0, failures = 0;
    const auto check = [&](bool ok, const char* message) {
        ++checks;
        if (!ok) { ++failures; std::cerr << "FAIL " << message << '\n'; }
    };
    juce::MemoryBlock data;
    if (!juce::File(VFD_FONT_FILE).loadFileAsData(data)) return 1;
    const auto face = juce::Typeface::createSystemTypefaceFor(data.getData(), data.getSize());
    if (face == nullptr) return 1;
    for (const float zoom : { 0.9f, 1.0f, 1.25f, 1.5f }) {
        const auto numbers = vfd::ui::numberFont(face, 13, zoom);
        const auto native = juce::Font(juce::FontOptions(face).withHeight(13 * zoom));
        check(numbers.getTypefacePtr() == face, "numeric labels retain the embedded typeface");
        check(std::abs(numbers.getHeight() - 13 * zoom) < 0.001f, "numeric labels scale with editor type");
        for (const auto* text : { "111", "888", "-24.7", "DOWNLOADING 75%" })
            check(std::abs(juce::GlyphArrangement::getStringWidth(numbers, text)
                           - juce::GlyphArrangement::getStringWidth(native, text)) < 0.001f,
                  "numeric labels retain natural advances, weight and tracking");
    }
    std::cout << "InfoTypeTests: " << checks << " checks, " << failures << " failures\n";
    return failures ? 1 : 0;
}
