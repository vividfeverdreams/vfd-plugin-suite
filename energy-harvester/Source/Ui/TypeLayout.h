#pragma once
#include <juce_graphics/juce_graphics.h>

namespace energy::ui {
inline const juce::Rectangle<int> presetPlate{118,53,340,27};
inline constexpr int presetArtTop=5,presetArtHeight=16;
inline const juce::Rectangle<int> screenSafe{110,98,346,86};
inline const juce::Rectangle<int> statusBounds{120,101,150,26},captionBounds{121,128,330,15};
inline const juce::Rectangle<int> setupViewBounds{110,130,340,54};
inline constexpr int setupScrollBarThickness=10,setupScrollGutter=12;
inline const int setupContentWidth=setupViewBounds.getWidth()-setupScrollBarThickness-setupScrollGutter;
inline juce::Rectangle<int> screenKeyBounds(int index) { return {120+index*64,150,60,28}; }
inline juce::Rectangle<int> tabHitBounds(int index) { return {274+index*46,101,43,27}; }
inline const juce::Rectangle<int> tabArtBounds{0,4,43,18};

}
