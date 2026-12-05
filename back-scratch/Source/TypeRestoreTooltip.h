#pragma once
#include "VfdUiKit.h"
#include <cmath>

namespace backScratch::typeRestore {
// Native TooltipWindow lives outside the editor's artwork transform. Scale its
// measured bounds and paint together, retaining the existing 100% presentation.
class TooltipLookAndFeel : public vfd::ui::MenuLookAndFeel {
public:
    TooltipLookAndFeel(juce::Colour screen, juce::Colour accent, juce::Typeface::Ptr faceIn)
        : MenuLookAndFeel(screen, accent, faceIn), face(std::move(faceIn)) {}

    void setTooltipScale(float scaleIn) { scale = scaleIn; }

    juce::Rectangle<int> getTooltipBounds(const juce::String& text, juce::Point<int> pos,
                                         juce::Rectangle<int> parent) override
    {
        const auto layout = tooltipLayout(text);
        const int width = int(std::ceil((std::ceil(layout.getWidth()) + 20) * scale));
        const int height = int(std::ceil((std::ceil(layout.getHeight()) + 16) * scale));
        return juce::Rectangle<int>(pos.x + juce::roundToInt(12 * scale),
                                    pos.y + juce::roundToInt(18 * scale), width, height)
            .constrainedWithin(parent);
    }

    void drawTooltip(juce::Graphics& g, const juce::String& text, int width, int height) override
    {
        g.fillAll(findColour(juce::TooltipWindow::backgroundColourId));
        juce::Graphics::ScopedSaveState state(g);
        g.addTransform(juce::AffineTransform::scale(scale));
        const auto bounds = juce::Rectangle<float>(float(width) / scale, float(height) / scale);
        g.setColour(findColour(juce::TooltipWindow::outlineColourId));
        g.drawRect(bounds, 1.0f);
        tooltipLayout(text).draw(g, bounds.reduced(10, 8));
    }

private:
    juce::TextLayout tooltipLayout(const juce::String& text) const
    {
        juce::AttributedString attributed;
        attributed.append(text, vfd::ui::textFont(face, vfd::ui::tooltipTextPx),
                          findColour(juce::TooltipWindow::textColourId));
        juce::TextLayout layout;
        layout.createLayout(attributed, vfd::ui::tooltipWrapPx);
        return layout;
    }

    juce::Typeface::Ptr face;
    float scale = 1.0f;
};
}
