#pragma once
#include <array>
#include "StutterProcessor.h"
#include "VfdHostKeys.h"
#include "VfdUiKit.h"
#include <juce_gui_extra/juce_gui_extra.h>
#include <memory>
#include <vector>

namespace vfd { class InfoButton; class InfoOverlay; }

// The teal enclosure is artwork; every label, value, graph and light is drawn here over it, in artwork pixels.
class StutterEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit StutterEditor (StutterProcessor&);
    ~StutterEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override { startTimer (isShowing() ? 33 : 250); }
    void mouseDown (const juce::MouseEvent&) override;
    std::unique_ptr<juce::ComponentTraverser> createKeyboardFocusTraverser() override
    { return vfd::HostKeys::createTraverser(); }

    // The window shows this part of Assets/DeviceShell-fullbleed.png: just inside the enclosure's outer edges,
    // where every pixel is the device, so no background shows in the window's corners (0.5.0; ARTWORK.md). All
    // layout stays in artwork coordinates. 0.4.3 showed (50, 54, 1024, 1304), the whole silhouette on black.
    static constexpr int cropX = 67, cropY = 64, cropW = 990, cropH = 1259, baseWidth = 660;

    // Hands the DRAG key's MIDI clip to the OS drag. Tests replace it, since a real drag needs a real mouse.
    std::function<bool (const juce::File&)> startExternalDrag;

private:
    friend int runStutterAudit (const juce::File&);
    friend void refreshStutterForShot (StutterEditor&);
    struct Knob;
    class Lane;
    class ScreenKey;
    class MidiKey;
    class PlateKey;
    class SlapSwitch;
    class LockButton;
    class DiceButton;

    void timerCallback() override;
    float scale() const noexcept { return (float) getWidth() / (float) cropW; }
    juce::Rectangle<int> toEditor (juce::Rectangle<float> art) const;
    juce::Font font (float height, bool italic = false) const;
    juce::Font captionFont (float height) const;
    void caption (juce::Graphics&, const juce::String&, juce::Rectangle<float>, float size, juce::Colour,
                  juce::Justification = juce::Justification::centredLeft, float kerning = 0.0f) const;
    void text (juce::Graphics&, const juce::String&, juce::Rectangle<float>, float size, juce::Colour,
               juce::Justification = juce::Justification::centredLeft, bool italic = false, float kerning = 0.0f) const;

    void addKnob (const char* id, const char* label, float cx, float cy, float rFace, float rArc, float arcW,
                  float labelY, float valueY, float labelSize, float valueSize, bool slapGroup, const char* tooltip);
    void drawKnob (juce::Graphics&, const Knob&) const;
    juce::String knobValueText (const Knob&) const;
    float knobNormalised (const Knob&) const;
    void drawScreen (juce::Graphics&) const;
    void drawLanes (juce::Graphics&, const StutterProcessor::Snapshot&) const; // the screen below the name row
    void drawPlates (juce::Graphics&) const;
    void drawHeader (juce::Graphics&) const;
    void refreshShell();
    void applyScale (float);
    void setParam (const juce::String& id, float value);
    float param (const juce::String& id) const;
    std::uint64_t displayKey() const;

    StutterProcessor& proc;
    juce::Image shell, scaledShell;
    juce::Typeface::Ptr semiBold, boldItalic;
    std::shared_ptr<vfd::ui::MenuLookAndFeel> skin;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::unique_ptr<Lane> lane;
    std::unique_ptr<ScreenKey> rollFrom, prev, next, randomKey, subSafe, presetMenu, presetDropdown, saveKey;
    std::array<std::unique_ptr<ScreenKey>, 4> rateKeys; // 1/4, 1/8, 1/16, 1/32
    // The row under the step lane: what the lane edits (GATE, SLAP), NUDGE and the step timing (DOTTED, TRIPLET).
    std::array<std::unique_ptr<ScreenKey>, 2> layerKeys, timingKeys;
    std::unique_ptr<ScreenKey> nudgeEarlier, nudgeLater;
    std::unique_ptr<MidiKey> midiKey;
    void showPresetMenu();
    // SAVE: the groove name becomes a text field; Return (or OK) saves the groove to USER, Escape cancels.
    void beginNaming();
    void finishNaming (bool save);
    juce::TextEditor nameEditor;
    bool naming = false;
    vfd::ui::SaveFlow saveFlow;
    vfd::ui::SaveBackend saveBackend;
    juce::MemoryBlock pendingSaveBytes;
    std::function<juce::File (const juce::String&)> pendingSaveFileFor;
    void refreshSaveFlow();
    void chooseSaveCollision (vfd::ui::CollisionChoice);
    std::unique_ptr<PlateKey> undoKey, redoKey;
    // A short lime message in the counter's place, such as SAVED TO USER.
    void flash (const juce::String&);
    juce::String flashText;
    double flashUntil = 0;   // ms
    juce::String saveProblem;
    std::unique_ptr<PlateKey> lockKey, gapsKey, wideKey;
    std::unique_ptr<SlapSwitch> slapSwitch;
    std::unique_ptr<LockButton> swingLock;
    std::unique_ptr<DiceButton> dice;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAttachments;
    std::unique_ptr<vfd::InfoButton> infoButton;
    std::unique_ptr<vfd::InfoOverlay> infoOverlay;
    std::unique_ptr<vfd::ui::Tooltips> tooltips;
    vfd::ui::IdlePolicy idle;
    double displayedPosition = 0;

    float ledLevel = 0;
    std::uint64_t lastKey = 0;
    bool sizeReady = false;

    // Last: listeners leave before any controls are destroyed. Use the on-screen arrows' path.
    vfd::HostKeys hostKeys { *this, [this] (int step) { if (! naming) { proc.stepGroove (step); idle.userInput (vfd::ui::monotonicMs()); repaint(); } } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StutterEditor)
};
