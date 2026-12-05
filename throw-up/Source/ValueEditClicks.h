#pragma once
#include <optional>

namespace throwup::ui {
// Shared by one editor's value readouts. JUCE delivers a modal dismissal's
// mouseDown, mouseUp and possibly mouseDoubleClick to the destination control.
// None of those callbacks (or delayed click-to-type) may reopen value editing.
class ValueEditClicks
{
public:
    void dismissedByClick (int click) noexcept { dismissal = click; }
    bool canStartEditing (int click) const noexcept { return ! dismissal || *dismissal != click; }

private:
    std::optional<int> dismissal;
};
}
