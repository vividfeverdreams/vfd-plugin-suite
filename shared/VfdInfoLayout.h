#pragma once
#include <algorithm>
#include <cmath>

namespace vfd {
// The original 480 x 708 composition is fitted once, at the editor's 100% size.
// Subsequent zooms scale that composition, including its viewport and hit targets.
struct InfoLayout {
    static constexpr int cardWidth = 480, cardHeight = 708;
    float scale, x, y;
    int viewportWidth, viewportHeight;

    static InfoLayout forEditor(float width, float height, float baseWidth, float baseHeight,
                                float editorZoom, int scrollbarWidth)
    {
        const auto baseline = std::min({ 1.0f, (baseWidth - 28.0f) / cardWidth,
                                        (baseHeight - 28.0f) / cardHeight });
        const auto zoom = std::max(0.001f, editorZoom);
        const auto scale = std::max(0.001f, baseline * zoom);
        const auto available = std::max(1.0f, height - 28.0f * zoom);
        // Editors round width and height separately. A sub-pixel margin difference must not add a scrollbar.
        const auto visibleHeight = available + 1.0f >= cardHeight * scale ? cardHeight
            : std::max(1, static_cast<int>(std::floor(available / scale)));
        return { scale, std::round((width - cardWidth * scale) * 0.5f),
                 std::round((height - visibleHeight * scale) * 0.5f),
                 cardWidth + (visibleHeight < cardHeight ? scrollbarWidth : 0), visibleHeight };
    }
};
} // namespace vfd
