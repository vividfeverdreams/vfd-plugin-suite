#pragma once
#include <juce_graphics/juce_graphics.h>
#include <array>
#include <optional>

namespace energy::test {
// Browsing recalls the saved patch, so an edited marker need not survive a
// round trip. Accept only the exact displayed folder/name and its S-2 marker.
inline std::optional<juce::String> presetIdentityFromTitle(const juce::String& title,
                                                         const juce::String& folder,
                                                         const juce::String& name) {
    const auto identity="Preset: "+folder+" / "+name;
    if(title==identity||title==identity+" *")return identity;
    return std::nullopt;
}
inline std::array<juce::Point<int>,5> tooltipProbePoints(juce::Rectangle<int> area) {
    return {area.getCentre(),area.getTopLeft(),area.getTopRight().translated(-1,0),
            area.getBottomLeft().translated(0,-1),area.getBottomRight().translated(-1,-1)};
}
inline bool tooltipPlacementReadable(juce::Rectangle<int> bounds,juce::Rectangle<int> reference,
                                     juce::Rectangle<int> available) {
    // 360 px of text plus the shared LAF's two 10 px horizontal insets.
    // Constraining a tip must move it, never crop or shrink its laid-out text.
    return !bounds.isEmpty()&&bounds.getWidth()<=360+20&&available.contains(bounds)
        &&bounds.getWidth()==reference.getWidth()&&bounds.getHeight()==reference.getHeight();
}
}
