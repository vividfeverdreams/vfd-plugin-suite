#pragma once
#include <juce_graphics/juce_graphics.h>
#include <array>
#include <vector>

namespace energy::ui {

// Everything the light show reacts to. Read from the processor's atomics once per frame.
struct LightInputs {
    bool active = true;        // useful signal seen within 250 ms; UI only
    bool gate = false;          // HARVEST as processed by the engine
    int state = 0;              // 0 off, 1 spinning, 2 at speed, 3 releasing, 4 stopped (Tape Stop / Brake at rest)
    float progress = 0;         // spin progress 0..1
    float ratio = 1;            // engine playback ratio: 1 normal, 0 standstill, negative while rewinding
    float level = 0;            // output block peak, linear
    bool bypassed = false;
    bool reducedMotion = false;
    bool dimmed = false;        // INFO page covers the device
};

// The HARVEST reactor: a jog-wheel rotor that turns at the engine's actual playback ratio (slowing to a stop
// for Tape Stop, running backwards for Rewind), static light in the board's real copper traces, a
// lip/rim glow that follows the audio and a soft power-down
// fade when a stop comes to rest. Works in the editor's 560 x 720 design coordinates. Message thread only.
class HarvestLights {
public:
    HarvestLights();
    void reset() noexcept;
    void advance(double seconds, const LightInputs&) noexcept;
    // Board layer: drawn over the shell and under the panels (caller clips away the display and plates).
    void paintBoard(juce::Graphics&) const;
    // Ring layer: the 40 LED segments with the rotor, lip glow and cap rim. Always drawn; static when idle.
    void paintRing(juce::Graphics&, float progress) const;
    bool needsFrames() const noexcept;
    std::array<int,9> displayState() const noexcept {
        const auto q=[](double v){return int(std::round(v*4096));};
        return {q(charge_),q(rotor_),q(speed_),q(level_),q(fill_),q(igniteAge_<.12?igniteAge_:1),int(still_),int(dim_),int(bypassed_)};
    }
    float charge() const noexcept { return charge_; }
    double rotorForTesting() const noexcept { return rotor_; }

    static constexpr float centreX = 280, centreY = 330, segmentRadius = 102, lipRadius = 121, capRadius = 90;
    static float tapeRatio(int state, float progress) noexcept;

private:
    struct Trace { juce::Path path; float length = 0, phase = 0; };
    float intensity() const noexcept;
    void paintTrace(juce::Graphics&, const Trace&, float lit) const;

    std::vector<Trace> traces_;
    // Motion state.
    float charge_ = 0, fadeFrom_ = 0, fadeTarget_ = 0, speed_ = 0, level_ = 0, fill_ = 0;
    double fadeElapsed_ = 0, rotor_ = 0, igniteAge_ = 10;
    int lastState_ = 0;
    bool lastGate_ = false, still_ = false, active_ = false, dim_ = false, bypassed_ = false;
};

}
