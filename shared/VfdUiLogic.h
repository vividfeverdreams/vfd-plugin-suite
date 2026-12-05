#pragma once

// JUCE-free UI policy. Never include this policy in parameter/state serialization.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace vfd::ui {
inline constexpr const char* kitVersion = "1.0.1";
inline constexpr float minimumTextPx = 10.0f, controlTextPx = 11.0f, infoMinimumTextPx = 12.0f;
inline constexpr float presetTextPx = 16.0f, menuTextPx = 16.0f, tooltipTextPx = 13.0f;
inline constexpr float infoTextPx = 14.0f, keyTargetPx = 27.0f, lockedGlyphPx = 10.0f;
inline constexpr int tooltipDelayMs = 600, tooltipWarmupMs = 500, tooltipWrapPx = 360;
inline constexpr int markerSilenceMs = 250, idleAfterMs = 1500;
inline constexpr float unselectedWhite = 0.75f, fineMultiplier = 0.1f;
inline constexpr const char* allLockedMessage = "Unlock a control for a new sound";
inline std::uint64_t monotonicMs() noexcept { return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }
inline float scaled(float px, float windowScale) noexcept { return px * std::max(0.1f, windowScale); }

// Measure at the final, floored font size. Never shrink or condense the font.
// A non-fitting single word returns empty: put its full wording in the tooltip.
template <typename Measure>
std::string fitLabel(std::string full, const std::string& shortForm, float width, Measure measure)
{
    if (width <= 0) return {};
    if (measure(full) <= width) return full;
    if (!shortForm.empty() && measure(shortForm) <= width) return shortForm;
    for (auto space = full.find_last_of(" \t"); space != std::string::npos; space = full.find_last_of(" \t")) {
        full.erase(space);
        if (measure(full) <= width) return full;
    }
    return {};
}

// Accumulate event-to-event motion; changing Shift never re-scales past motion.
// Call begin at mouse-down, drag on mouseDrag AND modifier changes, end at mouse-up.
class FineDrag {
public:
    void begin(double position, double normalisedValue) noexcept { anchor = std::isfinite(position) ? position : 0; value = std::isfinite(normalisedValue) ? std::clamp(normalisedValue, 0.0, 1.0) : 0; }
    double drag(double position, bool shift, double pixelsForFullRange = 250.0) noexcept {
        if (!std::isfinite(position)) return value;
        const auto delta = position - anchor; anchor = position;
        if (pixelsForFullRange > 0 && std::isfinite(delta))
            value = std::clamp(value + delta / pixelsForFullRange * (shift ? 0.1 : 1.0), 0.0, 1.0);
        return value;
    }
    double current() const noexcept { return value; }
private:
    double anchor = 0, value = 0;
};

enum class WheelPolicy { disabled, verticalSteps };
inline double wheelDelta(double x, double y, bool shift, WheelPolicy policy = WheelPolicy::disabled) noexcept
{
    if (policy == WheelPolicy::disabled || !std::isfinite(x) || !std::isfinite(y)
        || std::abs(y) <= 0 || std::abs(x) >= std::abs(y)) return 0;
    return (y > 0 ? 1.0 : -1.0) * (shift ? 0.0005 : 0.005); // one bounded normalised step/event
}

// The audio thread supplies a monotonic millisecond tick and the actual block peak.
// Zero-valued callbacks do NOT count as signal. One producer; GUI only reads.
struct AudioActivity {
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    static_assert(std::atomic<bool>::is_always_lock_free);
    void observe(float peak, bool hostPlaying, std::uint64_t nowMs) noexcept {
        playing.store(hostPlaying, std::memory_order_relaxed);
        if (std::isfinite(peak) && peak >= 0.001f) seen.store(nowMs + 1, std::memory_order_relaxed);
    }
    std::atomic<std::uint64_t> seen { 0 };
    std::atomic<bool> playing { false };
};
// Audio producer + GUI consumer: short hits survive until the next redraw.
class PeakHold {
public:
    static_assert(std::atomic<float>::is_always_lock_free);
    void push(float peak) noexcept {
        if (!std::isfinite(peak) || peak <= 0) return;
        auto old = value.load(std::memory_order_relaxed);
        while (peak > old && !value.compare_exchange_weak(old,peak,std::memory_order_relaxed)) {}
    }
    float consume() noexcept { return value.exchange(0,std::memory_order_relaxed); }
private:
    std::atomic<float> value { 0 };
};
class IdlePolicy {
public:
    void userInput(std::uint64_t nowMs) noexcept { input = nowMs + 1; }
    bool markersMoving(const AudioActivity& audio, std::uint64_t nowMs) const noexcept {
        return audio.playing.load(std::memory_order_relaxed) || recent(audio.seen.load(std::memory_order_relaxed), nowMs, markerSilenceMs);
    }
    bool awake(const AudioActivity& audio, std::uint64_t nowMs) const noexcept {
        return markersMoving(audio, nowMs) || recent(audio.seen.load(std::memory_order_relaxed), nowMs, idleAfterMs)
            || recent(input, nowMs, idleAfterMs);
    }
    // Keep a cheap 33 ms signal poll visible for prompt wake; repaint only dirty regions.
    int pollIntervalMs(bool visible) const noexcept { return visible ? 33 : 250; }
private:
    static bool recent(std::uint64_t stamp, std::uint64_t now, std::uint64_t duration) noexcept {
        return stamp != 0 && now >= stamp - 1 && now - (stamp - 1) < duration;
    }
    std::uint64_t input = 0;
};

// The writer receives EXACT existing serialized bytes in the JUCE adapter. It may
// not announce success or change the current preset name until readback succeeds.
enum class SaveStage { editing, collision, saved, cancelled };
enum class CollisionChoice { replace, copy, cancel };
struct WriteResult { bool ok = false; std::string reason; };
struct SaveBackend {
    std::function<bool(const std::string&)> exists;
    std::function<WriteResult(const std::string&, bool replace)> writeAndVerify;
};
class SaveFlow {
public:
    static constexpr auto defaultCollisionChoice = CollisionChoice::copy;
    std::string name, reason, savedName;
    SaveStage stage = SaveStage::editing;
    void submit(const SaveBackend& backend) {
        if (stage == SaveStage::saved || stage == SaveStage::cancelled) return;
        reason.clear();
        if (name.find_first_not_of(" \t\r\n") == std::string::npos) { fail("Enter a preset name"); return; }
        if (backend.exists(name)) { stage = SaveStage::collision; return; }
        write(backend, name, false);
    }
    void choose(CollisionChoice choice, const SaveBackend& backend) {
        if (stage != SaveStage::collision) return;
        if (choice == CollisionChoice::cancel) { stage = SaveStage::editing; return; }
        if (choice == CollisionChoice::replace) { write(backend, name, true); return; }
        for (unsigned int n = 2; n < 1000000; ++n) {
            const auto candidate = name + " " + std::to_string(n);
            if (!backend.exists(candidate)) { write(backend, candidate, false); return; }
        }
        fail("Couldn't find an unused name. Enter another name.");
    }
    void cancel() noexcept { stage = SaveStage::cancelled; }
    bool nameBoxOpen() const noexcept { return stage == SaveStage::editing || stage == SaveStage::collision; }
private:
    void fail(std::string message) { reason = std::move(message); stage = SaveStage::editing; }
    void write(const SaveBackend& backend, const std::string& target, bool replace) {
        const auto result = backend.writeAndVerify(target, replace);
        if (!result.ok) { fail(result.reason.empty() ? "Couldn't save. Check this folder's permissions and try again." : result.reason); return; }
        savedName = target; stage = SaveStage::saved; reason.clear();
    }
};

namespace words {
inline constexpr auto subSafe = "SUB SAFE", sync = "SYNC", confidence = "CONFIDENCE";
inline constexpr auto sound = "SOUND", current = "CURRENT", original = "ORIGINAL";
inline constexpr auto save = "SAVE", shuffle = "Load a different saved preset from factory and USER, keeping locks.";
inline constexpr auto generate = "Make a new sound, keeping locks.";
inline constexpr auto lock = "Lock for randomization", reset = "Reset to default";
inline constexpr auto choiceHelp = "Click to choose. Right-click to lock or reset.";
inline constexpr auto toggleHelp = "Click to turn on or off.", cornerHelp = "Click a corner name for its menu.";
} // namespace words
} // namespace vfd::ui
