#pragma once
#include "VfdUiLogic.h"

namespace backScratch::auditUi {
inline constexpr float artToEditor = 700.0f / 972.0f;
inline constexpr float keyArt = 38.0f; // 27.37 px at 100%, 24.63 at 90%
inline constexpr float textArt = vfd::ui::controlTextPx / artToEditor;
inline constexpr double flashMs = 120.0;
inline float flashAt(std::uint64_t start, std::uint64_t now) noexcept {
    return start == 0 || now < start ? 0.0f : float(std::max(0.0, 1.0 - double(now - start) / flashMs));
}
inline int meterSegments(float peak) noexcept { return int(std::ceil(std::clamp(peak, 0.0f, 1.0f) * 14)); }
inline float meterRelease(float previous, float incoming, double elapsedMs) noexcept {
    const auto result = std::max(incoming, previous * float(std::exp(-std::max(0.0, elapsedMs) / 180.0)));
    return result < 0.001f ? 0.0f : result;
}
inline float barWheel(float x, float y, bool shift, bool inertial, bool reversed) noexcept {
    return inertial ? 0.0f : float(vfd::ui::wheelDelta(x, reversed ? -y : y, shift, vfd::ui::WheelPolicy::verticalSteps));
}
}
