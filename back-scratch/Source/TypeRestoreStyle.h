#pragma once
#include "VfdUiKit.h"
#include "AuditUiPolicy.h"

namespace backScratch::typeRestore {
// All screen coordinates are in the original 972-unit art viewport.
// Preserve the approved sizes; only the old 13-unit ticks need a 10 px floor.
inline juce::Font font(juce::Typeface::Ptr face, float artHeight)
{
    return juce::Font(juce::FontOptions(face).withHeight(juce::jmax(14.0f, artHeight)));
}
inline constexpr float presetHeight = 38.0f;
inline juce::Rectangle<float> presetName() { return {229, 241, 375, 58}; }
inline juce::Rectangle<float> presetDropdown() { return {607, 251, 38, 47}; }
inline juce::Rectangle<float> infoKey() { return {492.8f, 1211.8f, 134.4f, 53.2f}; }
}
