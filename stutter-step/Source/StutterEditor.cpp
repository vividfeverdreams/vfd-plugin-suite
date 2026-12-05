#include "StutterEditor.h"
#include "BinaryData.h"
#include "VfdInfo.h"
#include <cmath>
#include <bit>

using namespace stutter;

namespace {
const juce::Colour bench { 0xff050d0e }, cream { 0xfff4ead2 }, glassText { 0xffddf8f2 }, glassMuted { 0xff6fa39d },
    aqua { 0xff5fe8d8 }, gateStroke { 0xff7ff5e6 }, lime { 0xffd3f76e }, ink { 0xff164244 }, pointerInk { 0xff183235 },
    keyFill { 0xff0a2a2c }, navy { 0xff1b2c5e }, badgeText { 0xff8fe9de }, panel { 0xff071d1f };

// Artwork coordinates, measured on Assets/DeviceShell.png (1120 x 1408).
// The step lane spans the screen; the row under it (0.5.0) holds GATE/SLAP, NUDGE and DOTTED/TRIPLET.
const juce::Rectangle<float> laneArt { 196, 286, 738, 128 }, toolRowArt { 196, 444, 738, 30 };
const juce::Rectangle<float> nudgeCaptionArt { 529, 444, 72, 30 };
// BEFORE's footer seats; the controls retain the audit's enlarged minimum hit height.
const juce::Rectangle<float> subSafeArt { 432, 514, 104, 32 }, outputArt { 552, 514, 104, 32 }, midiArt { 672, 514, 56, 32 },
    meterArt { 744, 494, 190, 52 };
const juce::Point<float> ledCentre { 948, 127 };
// All coordinates and font heights below are in the original artwork's pixels (2/3 editor px at 100%).
const juce::Rectangle<float> presetNameArt { 196, 228, 456, 42 };
const juce::Rectangle<float> screenHeaderArt { 196, 194, 738, 30 };

juce::Font controlFont (juce::Typeface::Ptr face, float height, float artScale, float zoom)
{
    return juce::Font (juce::FontOptions (face).withHeight (juce::jmax (10.0f * zoom, height * artScale)));
}

constexpr float startAngle = juce::MathConstants<float>::pi * 1.25f, sweep = juce::MathConstants<float>::pi * 1.5f;

juce::String swingWord (double s)
{
    return s < 0.515 ? "STRAIGHT" : s < 0.56 ? "LIGHT" : s < 0.62 ? "MEDIUM" : s < 0.655 ? "HEAVY"
         : s < 0.68 ? "TRIPLET" : s < 0.72 ? "LAZY" : "DRUNK";
}
juce::String percent (double v01) { return juce::String (juce::roundToInt (v01 * 100.0)) + "%"; }
juce::String hertz (float hz) { return hz >= 1000.0f ? juce::String (hz / 1000.0f, hz >= 10000.0f ? 0 : 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz"; }
const char* rateNames[] { "1/4", "1/8", "1/16", "1/32" };

// How long the 16 steps last, in bars ("1 BAR", "1\u00bd BARS", "\u2154 BAR").
juce::String spanText (double cycleBeats)
{
    const double bars = cycleBeats / 4.0;
    const int whole = (int) std::floor (bars + 1.0e-6);
    const double part = bars - whole;
    juce::String fraction;
    if (std::abs (part - 0.5) < 1.0e-6) fraction = juce::String::fromUTF8 ("\xc2\xbd");
    else if (std::abs (part - 1.0 / 3.0) < 1.0e-6) fraction = juce::String::fromUTF8 ("\xe2\x85\x93");
    else if (std::abs (part - 2.0 / 3.0) < 1.0e-6) fraction = juce::String::fromUTF8 ("\xe2\x85\x94");
    else if (std::abs (part - 0.75) < 1.0e-6) fraction = juce::String::fromUTF8 ("\xc2\xbe");
    else if (std::abs (part - 0.25) < 1.0e-6) fraction = juce::String::fromUTF8 ("\xc2\xbc");
    const juce::String number = (whole > 0 ? juce::String (whole) : juce::String()) + fraction;
    return number + (bars > 1.0 + 1.0e-6 ? " BARS" : " BAR");
}

juce::Image loadShell()
{
    return juce::ImageCache::getFromMemory (BinaryData::DeviceShellfullbleed_png, BinaryData::DeviceShellfullbleed_pngSize);
}

// Envelopes for the screen, built exactly as the processor builds them.
struct LaneModel
{
    Envelope gate, send, gaps;
    float closed = 0;
    LaneModel (const StutterProcessor::Snapshot& s)
    {
        closed = StutterProcessor::closedGain (s.depth);
        const double ramp = juce::jlimit (0.002, 0.45, (s.smoothMs / 1000.0) / s.stepSeconds());
        if (s.bypassed) gate.setConstant (1.0f); else gate.build (s.pattern, s.swing, s.length, ramp, closed, false);
        if (s.slapOn && ! s.bypassed) send.build (s.pattern, s.swing, s.length, ramp, 0.0f, true); else send.setConstant (0.0f);
        if (s.gaps && ! s.bypassed) gaps.buildInverseOf (gate, closed); else gaps.setConstant (1.0f);
    }
};

class Skin final : public vfd::ui::MenuLookAndFeel
{
public:
    explicit Skin (juce::Typeface::Ptr f) : MenuLookAndFeel (panel, aqua, f), face (std::move (f))
    {
        setColour (juce::PopupMenu::textColourId, glassText);
    }
    juce::Rectangle<int> getTooltipBounds (const juce::String& t, juce::Point<int> pos, juce::Rectangle<int> parent) override
    {
        const auto layout = tooltipLayout (t);
        return juce::Rectangle<int> (pos.x + 12, pos.y + 18, (int) std::ceil (layout.getWidth()) + 20,
                                     (int) std::ceil (layout.getHeight()) + 16).constrainedWithin (parent);
    }
    void drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h) override
    {
        g.fillAll (panel);
        g.setColour (findColour (juce::TooltipWindow::outlineColourId));
        g.drawRect (0, 0, w, h);
        tooltipLayout (t).draw (g, juce::Rectangle<float> (10, 8, (float) w - 20, (float) h - 16));
    }
private:
    juce::TextLayout tooltipLayout (const juce::String& t) const
    {
        juce::AttributedString s;
        s.setJustification (juce::Justification::centredLeft);
        s.append (t, juce::Font (juce::FontOptions (face).withHeight (14)), findColour (juce::TooltipWindow::textColourId));
        juce::TextLayout layout;
        layout.createLayoutWithBalancedLineLengths (s, 320);
        return layout;
    }
    juce::Typeface::Ptr face;
};
} // namespace

// ---------------------------------------------------------------------------------------------------------------------
// Controls

struct StutterEditor::Knob
{
    juce::String id, label;
    float cx, cy, rFace, rArc, arcW, labelY, valueY, labelSize, valueSize;
    bool slapGroup;
    struct Fine final : vfd::ui::FineSlider
    {
        std::function<bool()> beforeDrag;
        std::function<void()> beginEdit, endEdit, onContext;
        bool blockedDrag = false, editing = false;
        std::unique_ptr<juce::MouseEvent> downEvent;
        ~Fine() override { cancelDrag(); }
        void paint (juce::Graphics&) override {}
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (onContext) onContext(); return; }
            if (beginEdit) beginEdit();
            editing = true;
            blockedDrag = beforeDrag && ! beforeDrag();
            if (blockedDrag) { finishEdit(); return; }
            downEvent = std::make_unique<juce::MouseEvent> (e);
            pixelsForFullRange = sensitivity;
            FineSlider::mouseDown (e);
        }
        void mouseDrag (const juce::MouseEvent& e) override { if (! blockedDrag) FineSlider::mouseDrag (e); }
        void mouseUp (const juce::MouseEvent& e) override { if (! blockedDrag) FineSlider::mouseUp (e); finishEdit(); downEvent.reset(); }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (beginEdit) beginEdit();
            editing = true;
            if (! beforeDrag || beforeDrag()) juce::Slider::mouseDoubleClick (e);
            editing = false;
            if (endEdit) endEdit();
        }
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override {}
        void cancelDrag() { if (downEvent) FineSlider::mouseUp (*downEvent); finishEdit(); downEvent.reset(); }
        void finishEdit() { if (editing && endEdit) endEdit(); editing = false; }
        int sensitivity = 220;
    } slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    juce::Rectangle<float> hit() const
    {
        if (id == "output") return outputArt.withSizeKeepingCentre (outputArt.getWidth(), 41);
        const float r = rArc + arcW;
        return { cx - r, cy - r, 2 * r, 2 * r };
    }
};

// Dark keys on the screen glass: RATE, SUB SAFE, preset arrows, random groove and ROLL FROM.
class StutterEditor::ScreenKey final : public juce::Button
{
public:
    enum class Style { key, text, readout, left, right, down, shuffle, overlay };
    ScreenKey (const juce::String& name, Style st, juce::Typeface::Ptr f) : juce::Button (name), style (st), face (f)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (false);
        setTitle (name);
    }
    std::function<juce::String()> label;
    std::function<bool()> lit;
    void setSeat (juce::Rectangle<int> art, float zoom)
    {
        const int minimum = juce::roundToInt (27.0f * zoom);
        const auto hit = art.withSizeKeepingCentre (juce::jmax (minimum, art.getWidth()), juce::jmax (minimum, art.getHeight()));
        setBounds (hit);
        cap = art.translated (-hit.getX(), -hit.getY()).toFloat();
    }
    juce::Colour litColour = aqua; // SLAP lights lime, like the slap everywhere else
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto bounds = cap.isEmpty() ? getLocalBounds().toFloat() : cap;
        const auto s = bounds.getHeight() / 32.0f;
        const float zoom = (float) getParentWidth() / StutterEditor::baseWidth;
        auto r = bounds.reduced (1.0f * s);
        const bool on = lit && lit();
        const bool focus = hasKeyboardFocus (true);
        if (style == Style::overlay) {
            // An invisible hit area over drawn content: a faint wash on hover, a ring for keyboard focus.
            if (over || down) { g.setColour (aqua.withAlpha (down ? 0.10f : 0.05f)); g.fillRoundedRectangle (r, 6.0f * s); }
            if (focus) { g.setColour (aqua); g.drawRoundedRectangle (r, 6.0f * s, 2.0f * s); }
            vfd::ui::paintHeld (g, r, down);
            return;
        }
        if (style == Style::text) {
            const auto txt = label ? label() : getName();
            const auto split = txt.indexOf ("|");
            // Match BEFORE's 124 px line at 100%, retaining the 10 px font floor.
            g.setFont (controlFont (face, 15, s, zoom).withExtraKerningFactor (0.105f));
            // Share the counter's artwork baseline without moving the enlarged hit target.
            const auto line = r.withCentre ({ r.getCentreX(),
                (screenHeaderArt.getCentreY() - StutterEditor::cropY) * (float) getParentWidth() / StutterEditor::cropW - (float) getY() });
            g.setColour (over || focus ? glassText : glassMuted);
            const auto first = txt.substring (0, split), second = txt.substring (split + 1);
            g.drawText (first, line, juce::Justification::centredLeft, false);
            const auto w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), first);
            g.setColour (aqua);
            g.drawText (second, line.withTrimmedLeft (w), juce::Justification::centredLeft, false);
            vfd::ui::paintHeld (g, r, down);
            return;
        }
        const float radius = 7.0f * s;
        g.setColour (on ? litColour : keyFill.withAlpha (down ? 1.0f : 0.8f));
        g.fillRoundedRectangle (r, radius);
        g.setColour (on ? litColour : aqua.withAlpha (over || focus ? 0.6f : 0.26f));
        g.drawRoundedRectangle (r, radius, (focus ? 2.0f : 1.5f) * s);
        vfd::ui::paintHeld (g, r, down);
        if (style == Style::left || style == Style::right || style == Style::down) {
            juce::Path chevron;
            const auto c = r.getCentre();
            const float d = 6.0f * s;
            if (style == Style::down) {
                // Centre the ink in the cap, independent of the font's triangle glyph metrics.
                chevron.startNewSubPath (c.x - d, c.y - d * 0.6f);
                chevron.lineTo (c.x, c.y + d * 0.6f);
                chevron.lineTo (c.x + d, c.y - d * 0.6f);
            } else {
                const float side = style == Style::left ? 1.0f : -1.0f;
                chevron.startNewSubPath (c.x + d * 0.6f * side, c.y - d);
                chevron.lineTo (c.x - d * 0.6f * side, c.y);
                chevron.lineTo (c.x + d * 0.6f * side, c.y + d);
            }
            g.setColour (glassText);
            g.strokePath (chevron, juce::PathStrokeType (2.6f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            return;
        }
        if (style == Style::shuffle) {
            // BEFORE's full-height crossing arrows, with the same rounded weight as the navigation keys.
            const auto c = r.getCentre();
            const float x0 = c.x - 9.5f * s, x1 = c.x + 9.5f * s, xa = x0 + 2.5f * s, xb = x1 - 4.0f * s;
            const float h = 5.5f * s, head = 2.8f * s, gap = 2.4f * s, mid = (xa + xb) * 0.5f;
            juce::Path p;
            for (const float dir : { 1.0f, -1.0f }) {
                bool drawing = false;
                for (int i = 0; i <= 48; ++i) {
                    const float x = x0 + (x1 - x0) * (float) i / 48.0f, u = juce::jlimit (0.0f, 1.0f, (x - xa) / (xb - xa));
                    const juce::Point<float> pt { x, c.y + dir * h * (1.0f - 2.0f * u * u * (3.0f - 2.0f * u)) };
                    if (dir < 0 && std::abs (x - mid) < gap) { drawing = false; continue; }
                    if (drawing) p.lineTo (pt); else p.startNewSubPath (pt);
                    drawing = true;
                }
                const float y = c.y - dir * h;
                p.startNewSubPath (x1 - head, y - head);
                p.lineTo (x1, y);
                p.lineTo (x1 - head, y + head);
            }
            g.setColour (glassText);
            g.strokePath (p, juce::PathStrokeType (2.4f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            return;
        }
        g.setColour (on ? panel : style == Style::readout ? glassText : glassMuted);
        g.setFont (controlFont (face, style == Style::readout ? 16.0f : 15.0f, s, zoom));
        g.drawText (label ? label() : getName(), r, juce::Justification::centred, false);
    }
private:
    juce::Rectangle<float> cap;
    Style style;
    juce::Typeface::Ptr face;
};

// Pale molded keys on the slap plate, with a status LED.
class StutterEditor::PlateKey final : public juce::Button
{
public:
    PlateKey (const juce::String& name, juce::Typeface::Ptr f) : juce::Button (name), face (f)
    {
        setClickingTogglesState (true);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (false);
        setTitle (name);
    }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const bool utility = getName() == "UNDO" || getName() == "REDO";
        const float s = (float) getHeight() / (utility ? 41.0f : 52.0f);
        auto r = getLocalBounds().toFloat().reduced (2.0f * s);
        r.removeFromBottom (3.0f * s);
        // Balance mint clearance above/below the utility caps; keep their full hit targets.
        if (utility) {
            r.removeFromTop (4.0f * s);
            r.removeFromBottom (4.5f * s);
        }
        const float radius = 10.0f * s, travel = down ? 2.0f * s : 0.0f;
        g.setColour (juce::Colour (0xff9cc4c0));
        g.fillRoundedRectangle (r.translated (0, 3.0f * s), radius);
        r = r.translated (0, travel);
        g.setGradientFill ({ juce::Colour (0xfff6fbf8), 0, r.getY(), juce::Colour (0xffd6ece8), 0, r.getBottom(), false });
        g.fillRoundedRectangle (r, radius);
        g.setColour (ink.withAlpha (over || hasKeyboardFocus (true) ? 0.75f : 0.28f));
        g.drawRoundedRectangle (r, radius, (hasKeyboardFocus (true) ? 2.0f : 1.5f) * s);
        const auto led = juce::Rectangle<float> (8.0f * s, 8.0f * s).withCentre ({ r.getCentreX(), r.getY() + 13.0f * s });
        if (getToggleState()) {
            g.setColour (lime.withAlpha (0.5f));
            g.fillEllipse (led.expanded (4.0f * s));
            g.setColour (juce::Colour (0xffc9f56a));
        } else {
            g.setColour (juce::Colour (0xff4a6f6e));
        }
        g.fillEllipse (led);
        g.setColour (ink);
        g.setFont (controlFont (face, 14, s, (float) getParentWidth() / StutterEditor::baseWidth).withExtraKerningFactor (0.08f));
        if (utility) {
            // Utility keys use the family's small cream cap, without a toggle lamp.
            g.setGradientFill ({ cream, 0, r.getY(), juce::Colour (0xffd6ece8), 0, r.getBottom(), false });
            g.fillRoundedRectangle (r, radius);
            // Match the other small molded keys' ink and font, including when history is empty.
            g.setColour (ink);
        }
        g.drawText (getName(), utility ? r : r.withTrimmedTop (22.0f * s), utility ? juce::Justification::centred : juce::Justification::centredTop, false);
        vfd::ui::paintHeld (g, r, down);
    }
private:
    juce::Typeface::Ptr face;
};

class StutterEditor::SlapSwitch final : public juce::Button
{
public:
    explicit SlapSwitch (juce::Typeface::Ptr f) : juce::Button ("Slap"), face (f)
    {
        setClickingTogglesState (true);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (false);
        setTitle ("Slap delay on or off");
    }
    void paintButton (juce::Graphics& g, bool, bool down) override
    {
        const float s = (float) getHeight() / 41.0f;
        const auto r = getLocalBounds().toFloat().reduced (s);
        const bool on = getToggleState();
        g.setGradientFill ({ juce::Colour (0xff0c2c2e), 0, r.getY(), juce::Colour (0xff164446), 0, r.getBottom(), false });
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (hasKeyboardFocus (true) ? aqua : juce::Colours::white.withAlpha (0.35f));
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, s * (hasKeyboardFocus (true) ? 2.0f : 1.0f));
        const float d = r.getHeight() - 8.0f * s;
        const float x = on ? r.getRight() - d - 4.0f * s : r.getX() + 4.0f * s;
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (x, r.getY() + 6.0f * s, d, d);
        g.setGradientFill ({ juce::Colour (0xfffffaf0), x, r.getY(), juce::Colour (0xffe7dcc0), x, r.getBottom(), false });
        g.fillEllipse (x, r.getY() + 4.0f * s, d, d);
        g.setFont (controlFont (face, 15, s, (float) getParentWidth() / StutterEditor::baseWidth).withExtraKerningFactor (0.1f));
        g.setColour (on ? lime : glassMuted);
        g.drawText (on ? "ON" : "OFF", on ? r.withTrimmedRight (d + 6.0f * s) : r.withTrimmedLeft (d + 6.0f * s),
                    juce::Justification::centred, false);
        vfd::ui::paintHeld (g, r, down, r.getHeight() * 0.5f);
    }
private:
    juce::Typeface::Ptr face;
};

class StutterEditor::LockButton final : public juce::Button
{
public:
    LockButton() : juce::Button ("Lock swing")
    {
        setClickingTogglesState (true);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (false);
        setTitle ("Lock swing");
        setTooltip ("Keep this swing when you roll a new groove or load a factory groove.");
    }
    void paintButton (juce::Graphics& g, bool, bool down) override
    {
        const float zoom = (float) getHeight() / 27.0f;
        const auto at = getLocalBounds().toFloat().getCentre() - juce::Point<float> (5 * zoom, 5 * zoom);
        vfd::ui::drawPadlock (g, at, getToggleState(), aqua, zoom);
        vfd::ui::paintHeld (g, getLocalBounds().toFloat(), down);
    }
};

class StutterEditor::DiceButton final : public juce::Button
{
public:
    explicit DiceButton (juce::Typeface::Ptr f) : juce::Button ("New groove"), face (f)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (false);
        setTitle ("New groove");
        setTooltip ("Roll a new groove. Most rolls swing; ROLL FROM on the screen picks the family, and the padlock keeps your swing.");
    }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const float s = (float) getHeight() / 108.0f;
        const auto r = getLocalBounds().toFloat();
        if (down) { g.setColour (ink.withAlpha (0.16f)); g.fillRoundedRectangle (r.reduced (4.0f * s), 24.0f * s); }
        else if (over) { g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillRoundedRectangle (r.reduced (4.0f * s), 24.0f * s); }
        if (hasKeyboardFocus (true)) { g.setColour (aqua); g.drawRoundedRectangle (r.reduced (2.0f * s), 24.0f * s, 3.0f * s); }
        g.setFont (juce::Font (juce::FontOptions (face).withHeight (30.0f * s)).withExtraKerningFactor (0.02f));
        const juce::String label ("NEW GROOVE");
        const float textW = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), label);
        const float icon = 52.0f * s, gap = 18.0f * s, total = icon + gap + textW;
        const float x0 = r.getCentreX() - total * 0.5f, travel = down ? 3.0f * s : 0.0f;
        const auto die = juce::Rectangle<float> (x0, r.getCentreY() - icon * 0.5f + travel, icon, icon).reduced (3.0f * s);
        vfd::ui::drawDie (g, die, lime, juce::Colour (0xff29421a));
        g.setColour (navy);
        g.drawText (label, juce::Rectangle<float> (x0 + icon + gap, r.getY() + travel, textW + 4.0f, r.getHeight()), juce::Justification::centredLeft, false);
    }
private:
    juce::Typeface::Ptr face;
};

// DRAG: pull the groove out onto a MIDI track as a MIDI clip (MidiClip.h). A click alone says how.
class StutterEditor::MidiKey final : public juce::Component, public juce::SettableTooltipClient
{
public:
    MidiKey (StutterEditor& e, juce::Typeface::Ptr f) : editor (e), face (f)
    {
        setName ("Drag MIDI");
        setTitle ("Drag MIDI");
        setDescription ("Drag onto a MIDI track to drop this groove as a MIDI clip.");
        setTooltip ("Drag onto a MIDI track: drops this groove as a MIDI clip. A C1 note wherever the gate opens, "
                    "with your swing, LENGTH and RATE; ghosts play softer and ties hold.");
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
    }
    void paint (juce::Graphics& g) override
    {
        const auto s = (float) getHeight() / 41.0f;
        const auto r = getLocalBounds().toFloat().withSizeKeepingCentre ((float) getWidth(), 32.0f * s).reduced (1.0f * s);
        const bool over = isMouseOverOrDragging();
        g.setColour (dragging ? aqua : keyFill.withAlpha (isMouseButtonDown() ? 1.0f : 0.8f));
        g.fillRoundedRectangle (r, 7.0f * s);
        g.setColour (dragging ? aqua : aqua.withAlpha (over ? 0.6f : 0.26f));
        g.drawRoundedRectangle (r, 7.0f * s, 1.5f * s);
        // A grip (two columns of three dots), then DRAG.
        const auto f = controlFont (face, 15, s, (float) getParentWidth() / StutterEditor::baseWidth).withExtraKerningFactor (0.04f);
        const juce::String label ("DRAG");
        const float textW = juce::GlyphArrangement::getStringWidth (f, label);
        const float dot = 2.6f * s, pitch = 4.4f * s, gap = 5.0f * s, gripW = dot + pitch;
        const float x0 = r.getCentreX() - (gripW + gap + textW) * 0.5f;
        g.setColour (dragging ? panel : over ? glassText : glassMuted);
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 2; ++col)
                g.fillEllipse (x0 + (float) col * pitch, r.getCentreY() - pitch - dot * 0.5f + (float) row * pitch, dot, dot);
        g.setFont (f);
        g.drawText (label, juce::Rectangle<float> (x0 + gripW + gap, r.getY(), textW + 2.0f, r.getHeight()), juce::Justification::centredLeft, false);
        vfd::ui::paintHeld (g, r, isMouseButtonDown());
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override { dragged = false; repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragged || e.getDistanceFromDragStart() < 5) return;
        dragged = true;
        const auto file = editor.proc.writeMidiClip (StutterProcessor::midiClipFolder());
        if (file == juce::File()) { editor.flash ("COULDN'T WRITE THE MIDI CLIP"); return; }
        editor.flash ("DROP IT ON A MIDI TRACK");
        dragging = editor.startExternalDrag != nullptr && editor.startExternalDrag (file);
        repaint();
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! dragged && e.mouseWasClicked()) editor.flash ("DRAG THIS KEY ONTO A MIDI TRACK");
        dragEnded();
    }
    void dragEnded() { dragging = false; repaint(); }
private:
    StutterEditor& editor;
    juce::Typeface::Ptr face;
    bool dragged = false, dragging = false;
};

// The step lane: gate shape, swing, echo energy, slap sends and playhead. GATE/SLAP under it picks what clicks edit.
class StutterEditor::Lane final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Lane (StutterEditor& e) : editor (e)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle ("Step lane");
        updateTooltip();
    }
    ~Lane() override { if (gesture) editor.proc.endPatternEdit(); }
    bool slapLayer() const { return editor.proc.editLayer.load() == 1; }
    void updateTooltip()
    {
        const bool slapMode = slapLayer();
        if (slapMode == tooltipForSlap && getTooltip().isNotEmpty()) return;
        tooltipForSlap = slapMode;
        setDescription (slapMode
            ? "Editing slap sends. Click a sounding step to send it to the slap, click again to stop. Drag up or down for how much it sends; drag across to draw."
            : "Editing the gate. Click a step: hit, ghost, off. Shift-click ties it to the step before. Right-click toggles its slap send.");
        setTooltip (slapMode
            ? "SLAP: click a sounding step to send it to the slap, click again to stop. Drag up or down for how much; drag across to draw."
            : "GATE: click a step for hit, ghost, off. Shift-click ties it to the step before. Right-click: slap send.");
    }
    void paint (juce::Graphics& g) override
    {
        const auto snap = editor.proc.snapshot();
        const LaneModel m (snap);
        const bool slapMode = slapLayer();
        const float s = (float) getWidth() / laneArt.getWidth();
        g.addTransform (juce::AffineTransform::scale (s));
        const float W = laneArt.getWidth(), H = laneArt.getHeight();
        g.fillAll (panel);
        const auto xOf = [W] (double t) { return (float) (t / numSteps * W); };
        const auto yOf = [H] (float v) { return H - 10.0f - v * (H - 22.0f); };

        // Step lines, and stronger lines where the labels under the lane sit (beats, or bars for long cycles).
        for (int i = 0; i <= numSteps; ++i) {
            g.setColour (aqua.withAlpha (0.07f));
            g.fillRect (xOf (i) - 0.5f, 4.0f, 1.0f, H - 8.0f);
        }
        const double cycle = numSteps * StutterProcessor::stepBeats (snap.rate, snap.timing), unit = cycle <= 4.0 + 1.0e-9 ? 1.0 : 4.0;
        if (unit > 1.0 && cycle < numSteps - 1.0e-9) {
            g.setColour (aqua.withAlpha (0.11f)); // beats inside the bars, when a beat is wider than a step
            for (int k = 1; k < cycle - 1.0e-9; ++k)
                g.fillRect ((float) (k / cycle) * W - 0.5f, 4.0f, 1.0f, H - 8.0f);
        }
        g.setColour (aqua.withAlpha (0.2f));
        for (int k = 0; k * unit < cycle + 1.0e-9; ++k)
            g.fillRect ((float) (k * unit / cycle) * W - 0.5f, 4.0f, 1.0f, H - 8.0f);
        if (snap.swing > 0.505) {
            g.setColour (juce::Colour (0xffa0dcd6).withAlpha (slapMode ? 0.3f : 0.55f));
            for (int i = 1; i < numSteps; i += 2) {
                const float x0 = xOf (i), x1 = xOf (stepStart (i, snap.swing));
                g.drawLine (x0, 6.0f, x1 - 3.0f, 6.0f, 1.4f);
                juce::Path head;
                head.addTriangle (x1, 6.0f, x1 - 5.0f, 3.0f, x1 - 5.0f, 9.0f);
                g.fillPath (head);
            }
        }
        const auto drawEchoes = [&] (float base, float span) {
            // Echo energy, sampled the way the slap hears the send.
            if (! snap.slapOn || snap.bypassed) return;
            const double d = snap.slapSeconds() / snap.stepSeconds();
            const float visMix = 0.3f + 0.7f * (float) snap.mix;
            for (float x = 0; x < W; x += 2.0f) {
                const double t = x / W * numSteps;
                float e = 0, amp = 1;
                for (int k = 1; k <= 7 && amp > 0.04f; ++k) { e += amp * m.send.eval (t - k * d); amp *= (float) snap.feedback; }
                e *= m.gaps.eval (t) * visMix;
                if (e < 0.01f) continue;
                const float h = juce::jmin (1.0f, e) * (H - 22.0f);
                g.setColour (lime.withAlpha (base + span * juce::jmin (1.0f, e)));
                g.fillRect (x, H - 10.0f - h, 2.0f, h);
            }
        };
        if (! slapMode) drawEchoes (0.18f, 0.4f);
        if (m.closed > 0.001f && ! snap.bypassed) {
            juce::Path floor;
            floor.startNewSubPath (0, yOf (m.closed));
            floor.lineTo (W, yOf (m.closed));
            const float dash[] { 4.0f, 5.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (floor, floor, dash, 2);
            g.setColour (aqua.withAlpha (slapMode ? 0.15f : 0.35f));
            g.fillPath (floor);
        }
        juce::Path shape, line;
        shape.startNewSubPath (0, H - 10.0f);
        for (float x = 0; x <= W; x += 1.0f) {
            const float y = yOf (m.gate.eval (x / W * numSteps));
            shape.lineTo (x, y);
            if (x == 0.0f) line.startNewSubPath (x, y); else line.lineTo (x, y);
        }
        shape.lineTo (W, H - 10.0f);
        shape.closeSubPath();
        if (slapMode) {
            // The gate steps back: a faint outline to play against.
            g.setColour (aqua.withAlpha (0.07f));
            g.fillPath (shape);
            g.setColour (gateStroke);
            g.strokePath (line, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        } else {
            g.setGradientFill ({ aqua.withAlpha (0.55f), 0, 8, aqua.withAlpha (0.06f), 0, H, false });
            g.fillPath (shape);
            g.setColour (aqua.withAlpha (0.22f));
            g.strokePath (line, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (gateStroke);
            g.strokePath (line, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        for (int i = 0; i < numSteps; ++i) {
            const auto v = snap.pattern[(size_t) i].v;
            const float a = v == Step::hit ? 0.95f : v == Step::ghost ? 0.5f : v == Step::tie ? 0.28f : 0.1f;
            g.setColour (gateStroke.withAlpha (slapMode ? a * 0.35f : a));
            g.fillRect (xOf (stepStart (i, snap.swing)) + 2.0f, H - 5.0f, xOf (slotLength (i, snap.swing)) - 4.0f, 4.0f);
        }
        if (slapMode) {
            drawEchoes (0.14f, 0.3f);
            drawSends (g, snap, W, H);
        } else {
            // Which hits send to the slap: a lime dot under each, brighter for a bigger send.
            for (int i = 0; i < numSteps; ++i) {
                const auto& c = snap.pattern[(size_t) i];
                if (! c.slap || eventOwner (snap.pattern, i) != i) continue;
                const juce::Point<float> centre { xOf (stepStart (i, snap.swing) + slotLength (i, snap.swing) * 0.5), H - 15.0f };
                g.setColour (lime.withAlpha (0.3f));
                g.fillEllipse (juce::Rectangle<float> (13, 13).withCentre (centre));
                g.setColour (lime.withAlpha (0.45f + 0.55f * sendGain (c)));
                g.fillEllipse (juce::Rectangle<float> (8, 8).withCentre (centre));
            }
        }
        // Current step and playhead.
        const double pos = editor.displayedPosition;
        const int cur = stepAt (pos, snap.swing);
        g.setColour (juce::Colours::white.withAlpha (0.045f));
        g.fillRect (xOf (stepStart (cur, snap.swing)), 4.0f, xOf (slotLength (cur, snap.swing)), H - 8.0f);
        const float px = xOf (pos);
        g.setColour (cream.withAlpha (0.25f));
        g.fillRect (px - 2.5f, 2.0f, 5.0f, H - 4.0f);
        g.setColour (cream.withAlpha (0.95f));
        g.fillRect (px - 0.8f, 2.0f, 1.6f, H - 4.0f);
    }

    // SLAP: one column per note, on the step that starts it; its height is how much the note sends.
    void drawSends (juce::Graphics& g, const StutterProcessor::Snapshot& snap, float W, float H) const
    {
        const auto xOf = [W] (double t) { return (float) (t / numSteps * W); };
        const auto font = editor.captionFont (13).withExtraKerningFactor (0.06f);
        for (int i = 0; i < numSteps; ++i) {
            const auto& c = snap.pattern[(size_t) i];
            const int owner = eventOwner (snap.pattern, i);
            const float x0 = xOf (stepStart (i, snap.swing)), w = xOf (slotLength (i, snap.swing));
            if (owner < 0) {
                g.setColour (lime.withAlpha (0.16f));
                g.fillEllipse (juce::Rectangle<float> (5, 5).withCentre ({ x0 + w * 0.5f, H - 15.0f }));
                continue;
            }
            if (owner != i) {
                // A held step belongs to the note before it: a thin lime tail, sending (or not) with that note.
                g.setColour (lime.withAlpha (snap.pattern[(size_t) owner].slap ? 0.5f : 0.18f));
                g.fillRect (x0 - 2.0f, H - 13.0f, w, 3.0f);
                continue;
            }
            const auto slot = juce::Rectangle<float> (x0 + 4.0f, 12.0f, juce::jmax (4.0f, w - 8.0f), H - 22.0f);
            const bool hot = i == activeOwner;
            if (c.slap) {
                const float top = slot.getBottom() - sendGain (c) * slot.getHeight();
                const auto column = slot.withTop (top);
                g.setGradientFill ({ lime.withAlpha (c.v == Step::ghost ? 0.55f : 0.8f), 0, top, lime.withAlpha (0.35f), 0, slot.getBottom(), false });
                g.fillRoundedRectangle (column, 3.0f);
                g.setColour (lime);
                g.fillRoundedRectangle (column.withHeight (3.0f), 1.5f);
                if (hot) {
                    g.setColour (lime.withAlpha (0.9f));
                    g.drawRoundedRectangle (slot.expanded (1.5f), 3.0f, 1.0f);
                }
            } else {
                g.setColour (lime.withAlpha (hot ? 0.6f : 0.28f));
                g.drawRoundedRectangle (slot, 3.0f, hot ? 1.6f : 1.2f);
            }
            if (hot) {
                // The send amount, above the column (or inside its top when it is full).
                const juce::String amount = c.slap ? juce::String (juce::roundToInt (sendGain (c) * 100.0f)) + "%" : juce::String ("OFF");
                const float tw = juce::GlyphArrangement::getStringWidth (font, amount) + 10.0f;
                const float top = c.slap ? slot.getBottom() - sendGain (c) * slot.getHeight() : slot.getY() + slot.getHeight() * 0.5f;
                auto tag = juce::Rectangle<float> (tw, 18.0f).withCentre ({ slot.getCentreX(), juce::jmax (12.0f, top - 13.0f) + 0.0f });
                tag = tag.withX (juce::jlimit (0.0f, W - tw, tag.getX()));
                g.setColour (panel.withAlpha (0.92f));
                g.fillRoundedRectangle (tag, 4.0f);
                g.setColour (lime);
                g.setFont (font);
                g.drawText (amount, tag, juce::Justification::centred, false);
            }
        }
    }

    int stepUnder (juce::Point<float> p) const
    {
        const double t = juce::jlimit (0.0, 15.9999, (double) p.x / getWidth() * numSteps);
        return stepAt (t, editor.proc.snapshot().swing);
    }
    int sendLevelAt (float y) const
    {
        const float H = laneArt.getHeight(), local = y / ((float) getHeight() / H);
        const float v = juce::jlimit (0.0f, 1.0f, (H - 10.0f - local) / (H - 22.0f));
        return juce::jlimit (1, fullSend, juce::roundToInt (v * fullSend));
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const int owner = slapLayer() ? eventOwner (editor.proc.getPattern(), stepUnder (e.position)) : -1;
        if (owner != activeOwner) { activeOwner = owner; repaint(); }
    }
    void mouseExit (const juce::MouseEvent&) override { if (! isMouseButtonDown() && activeOwner >= 0) { activeOwner = -1; repaint(); } }
    void mouseDown (const juce::MouseEvent& e) override
    {
        editor.idle.userInput (vfd::ui::monotonicMs());
        editor.proc.beginPatternEdit();
        gesture = true;
        const auto snap = editor.proc.snapshot();
        const int i = stepUnder (e.position);
        drawing = false;
        if (slapLayer()) {
            pressedOwner = eventOwner (snap.pattern, i);
            activeOwner = pressedOwner;
            if (e.mods.isPopupMenu()) { toggleSend (pressedOwner); pressedOwner = -2; }
            repaint();
            return;
        }
        auto cell = snap.pattern[(size_t) i];
        if (e.mods.isPopupMenu()) cell.slap = ! cell.slap;
        else if (e.mods.isShiftDown()) cell.v = (cell.v == Step::tie || i == 0 || snap.pattern[(size_t) i - 1].v == Step::off) ? Step::hit : Step::tie;
        else cell.v = cell.v == Step::hit ? Step::ghost : cell.v == Step::ghost ? Step::off : Step::hit;
        editor.proc.setCell (i, cell);
        editor.repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        editor.idle.userInput (vfd::ui::monotonicMs());
        if (! slapLayer() || e.mods.isPopupMenu()) return;
        if (! drawing && e.getDistanceFromDragStart() < 4) return;
        drawing = true;
        const auto pattern = editor.proc.getPattern();
        const int owner = eventOwner (pattern, stepUnder (e.position));
        activeOwner = owner;
        if (owner >= 0) {
            auto cell = pattern[(size_t) owner];
            const int level = sendLevelAt (e.position.y);
            if (! cell.slap || cell.send != level) {
                cell.slap = true;
                cell.send = (std::uint8_t) level;
                editor.proc.setCell (owner, cell);
            }
        }
        editor.repaint();
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (slapLayer() && ! drawing && ! e.mods.isPopupMenu() && pressedOwner != -2) toggleSend (pressedOwner);
        if (gesture) editor.proc.endPatternEdit();
        gesture = false;
        drawing = false;
        pressedOwner = -2;
        if (! isMouseOver()) activeOwner = -1;
        editor.repaint();
    }
private:
    void toggleSend (int owner)
    {
        if (owner < 0) { editor.flash ("SLAP SENDS GO ON STEPS THAT SOUND"); return; }
        auto cell = editor.proc.getPattern()[(size_t) owner];
        cell.slap = ! cell.slap;
        editor.proc.setCell (owner, cell);
        editor.repaint();
    }
    StutterEditor& editor;
    int activeOwner = -1, pressedOwner = -2; // -2: no press to finish; -1: pressed a silent step
    bool drawing = false, tooltipForSlap = false, gesture = false;
};

// ---------------------------------------------------------------------------------------------------------------------

StutterEditor::StutterEditor (StutterProcessor& p)
    : AudioProcessorEditor (p), proc (p), shell (loadShell()),
      semiBold (juce::Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchSemiBold_ttf, BinaryData::ChakraPetchSemiBold_ttfSize)),
      boldItalic (juce::Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchBoldItalic_ttf, BinaryData::ChakraPetchBoldItalic_ttfSize)),
      skin (std::make_shared<Skin> (semiBold))
{
    setLookAndFeel (skin.get());
    tooltips = std::make_unique<vfd::ui::Tooltips> (*skin);
    setOpaque (true);
    addMouseListener (this, true); // cancel SAVE only on another key, including descendant controls

    addKnob ("swing", "SWING", 350, 818, 112, 124, 9, 0, 0, 18, 30, false,
             "Swing: where the second step of each pair lands. 50% is straight, 66.7% is triplet, 75% is fully dotted.");
    addKnob ("length", "LENGTH", 584, 905, 42, 51, 6, 818, 968, 18, 19, false, "How long each step stays open, as a share of its slot.");
    addKnob ("smooth", "SMOOTH", 724, 905, 42, 51, 6, 818, 968, 18, 19, false,
             "Gate edge time. Short is choppy; longer is rounder and click-free on subs. The attack is centred on the beat.");
    addKnob ("depth", "DEPTH", 864, 905, 42, 51, 6, 818, 968, 18, 19, false, "How far the gate closes between hits. FULL is silence.");
    addKnob ("slapTime", "TIME", 432, 1118, 37, 45, 5, 1041, 1172, 16, 17, true,
             "Slap time in ms. With SYNC on it follows the swing, so a downbeat's echo lands on the swung off-step. Dragging unlocks at the shown time up to 250 ms. Longer times stay synced; use SYNC to choose free time.");
    addKnob ("slapFeedback", "FEEDBACK", 540, 1118, 37, 45, 5, 1041, 1172, 16, 17, true, "How many repeats each slap leaves.");
    addKnob ("slapTone", "TONE", 648, 1118, 37, 45, 5, 1041, 1172, 16, 17, true, "Darkens or brightens the echoes. The tone sits inside the feedback, so repeats get darker.");
    addKnob ("slapMix", "MIX", 756, 1118, 37, 45, 5, 1041, 1172, 16, 17, true, "Echo level over the gated sound. The dry level is unchanged.");
    // The same attached Fine slider/undo gesture now drives BEFORE's drag readout.
    addKnob ("output", "OUTPUT", 604, 530, 23, 30, 4, 494, 514, 12, 16, false,
             "Output level. Drag up or down; double-click for 0 dB.");
    for (auto& k : knobs) {
        if (k->id == "swing") k->slider.onContext = [this] {
            proc.lockSwing = ! proc.lockSwing;
            swingLock->setToggleState (proc.lockSwing, juce::dontSendNotification);
            repaint();
        };
        if (k->id == "slapTime")
            k->slider.beforeDrag = [this] {
                if (param ("slapLock") < 0.5f) return true;
                const auto ms = (float) (proc.snapshot().slapSeconds() * 1000.0);
                // Free TIME's permanent range cannot represent a longer lock. Keep it intact,
                // rather than silently shortening the echo on mouse-down, wheel or double-click.
                if (ms > 250.0f) return false;
                setParam ("slapTime", ms);
                setParam ("slapLock", 0.0f);
                return true;
            };
    }

    lane = std::make_unique<Lane> (*this);
    addAndMakeVisible (*lane);

    rollFrom = std::make_unique<ScreenKey> ("Roll from", ScreenKey::Style::text, semiBold);
    rollFrom->label = [this] { return juce::String ("ROLL FROM ") + juce::String::charToString (0x25BE) + " |"
                                      + (proc.rollFrom < 0 ? juce::String ("ALL GROOVES") : juce::String (familyName ((Family) proc.rollFrom.load()))); };
    rollFrom->setTooltip ("Which groove family NEW GROOVE rolls from. Click to cycle.");
    rollFrom->onClick = [this] { proc.rollFrom = proc.rollFrom + 1 >= (int) Family::count ? -1 : proc.rollFrom + 1; repaint(); };
    presetMenu = std::make_unique<ScreenKey> ("Grooves", ScreenKey::Style::overlay, semiBold);
    presetMenu->setTooltip ("Browse the factory grooves by folder, and your saved grooves in USER.");
    presetMenu->onClick = [this] { if (! naming) showPresetMenu(); };
    presetDropdown = std::make_unique<ScreenKey> ("Preset menu", ScreenKey::Style::down, semiBold);
    presetDropdown->onClick = presetMenu->onClick;
    for (auto* b : { presetMenu.get(), presetDropdown.get() }) {
        vfd::ui::openMenuOnPress (*b);
        // Defer menu creation until JUCE has finished its initiating button handler.
        b->onClick = [safe = juce::Component::SafePointer<StutterEditor> (this)] {
            juce::MessageManager::callAsync ([safe] { if (safe && ! safe->naming) safe->showPresetMenu(); });
        };
    }
    saveKey = std::make_unique<ScreenKey> ("Save groove", ScreenKey::Style::key, semiBold);
    saveKey->label = [this] { return juce::String (naming ? "OK" : "SAVE"); };
    saveKey->lit = [this] { return naming; };
    saveKey->setMouseClickGrabsKeyboardFocus (false); // OK saves explicitly after the field releases focus
    saveKey->setTooltip ("Save this groove to your USER grooves (in the groove menu). Name it, then press Return.");
    saveKey->onClick = [this] { if (naming) finishNaming (true); else beginNaming(); };
    prev = std::make_unique<ScreenKey> ("Previous groove", ScreenKey::Style::left, semiBold);
    next = std::make_unique<ScreenKey> ("Next groove", ScreenKey::Style::right, semiBold);
    prev->onClick = [this] { if (! naming) { proc.stepGroove (-1); repaint(); } };
    next->onClick = [this] { if (! naming) { proc.stepGroove (1); repaint(); } };
    prev->setTooltip ("Previous groove (the factory grooves, then your USER grooves)");
    next->setTooltip ("Next groove (the factory grooves, then your USER grooves)");
    randomKey = std::make_unique<ScreenKey> ("Random groove", ScreenKey::Style::shuffle, semiBold);
    randomKey->onClick = [this] { if (! naming) { proc.loadRandomGroove(); repaint(); } };
    randomKey->setTooltip ("Random groove: loads one of the factory grooves or your USER grooves. NEW GROOVE makes a brand-new one instead.");
    nameEditor.setTitle ("Groove name");
    nameEditor.setMultiLine (false);
    nameEditor.setInputRestrictions (48);
    nameEditor.setIndents (10, 0);
    nameEditor.setJustification (juce::Justification::centredLeft);
    nameEditor.setColour (juce::TextEditor::backgroundColourId, keyFill);
    nameEditor.setColour (juce::TextEditor::textColourId, glassText);
    nameEditor.setColour (juce::TextEditor::outlineColourId, aqua.withAlpha (0.6f));
    nameEditor.setColour (juce::TextEditor::focusedOutlineColourId, aqua);
    nameEditor.setColour (juce::TextEditor::highlightColourId, aqua.withAlpha (0.35f));
    nameEditor.setColour (juce::TextEditor::highlightedTextColourId, glassText);
    nameEditor.setColour (juce::CaretComponent::caretColourId, aqua);
    nameEditor.onReturnKey = [this] { finishNaming (true); };
    nameEditor.onEscapeKey = [this] { finishNaming (false); };
    // A host/window focus change must leave the typed name intact.
    addChildComponent (nameEditor);
    subSafe = std::make_unique<ScreenKey> ("Sub safe", ScreenKey::Style::readout, semiBold);
    subSafe->label = [this] { const int i = juce::roundToInt (param ("subSafe")); return juce::String (i == 0 ? "OFF" : i == 1 ? "80 Hz" : i == 2 ? "120 Hz" : "200 Hz"); };
    subSafe->setTooltip ("Lows below this never reach the slap, so the sub stays clean and mono. Click to cycle.");
    subSafe->onClick = [this] { setParam ("subSafe", (float) ((juce::roundToInt (param ("subSafe")) + 1) % 4)); repaint(); };
    for (int i = 0; i < (int) rateKeys.size(); ++i) {
        auto& key = rateKeys[(size_t) i];
        key = std::make_unique<ScreenKey> (juce::String ("Rate ") + rateNames[i], ScreenKey::Style::key, semiBold);
        key->label = [i] { return juce::String (rateNames[i]); };
        key->lit = [this, i] { return juce::roundToInt (param ("rate")) == i; };
        key->setTooltip ("Step size. The 16 steps span 4 bars at 1/4, 2 bars at 1/8, 1 bar at 1/16 and half a bar at 1/32. "
                         "DOTTED and TRIPLET under the lane stretch or squeeze it.");
        key->onClick = [this, i] { setParam ("rate", (float) i); repaint(); };
    }
    // Under the lane: what clicks edit (GATE or SLAP), NUDGE, and the step timing.
    const char* layerNames[] { "GATE", "SLAP" };
    for (int i = 0; i < 2; ++i) {
        auto& key = layerKeys[(size_t) i];
        key = std::make_unique<ScreenKey> (juce::String ("Edit ") + juce::String (layerNames[i]).toLowerCase(), ScreenKey::Style::key, semiBold);
        key->label = [name = juce::String (layerNames[i])] { return name; };
        key->lit = [this, i] { return proc.editLayer.load() == i; };
        key->litColour = i == 0 ? aqua : lime;
        key->onClick = [this, i] { proc.editLayer = i; lane->updateTooltip(); repaint(); };
    }
    layerKeys[0]->setTooltip ("Clicks in the lane edit the gate: hit, ghost, off and ties.");
    layerKeys[1]->setTooltip ("Clicks in the lane edit the slap sends: which steps echo, and how much (drag up or down).");
    nudgeEarlier = std::make_unique<ScreenKey> ("Nudge earlier", ScreenKey::Style::left, semiBold);
    nudgeLater = std::make_unique<ScreenKey> ("Nudge later", ScreenKey::Style::right, semiBold);
    nudgeEarlier->onClick = [this] { proc.nudge (-1); repaint(); };
    nudgeLater->onClick = [this] { proc.nudge (1); repaint(); };
    nudgeEarlier->setTooltip ("Nudge the whole groove one step earlier. It wraps around, and every step keeps its hit, ghost, tie and slap send.");
    nudgeLater->setTooltip ("Nudge the whole groove one step later. It wraps around, and every step keeps its hit, ghost, tie and slap send.");
    const char* timingNames[] { "DOTTED", "TRIPLET" };
    for (int i = 0; i < 2; ++i) {
        auto& key = timingKeys[(size_t) i];
        const int timing = i + 1;
        key = std::make_unique<ScreenKey> (juce::String (i == 0 ? "Dotted" : "Triplet") + " timing", ScreenKey::Style::key, semiBold);
        key->label = [name = juce::String (timingNames[i])] { return name; };
        key->lit = [this, timing] { return juce::roundToInt (param ("timing")) == timing; };
        key->onClick = [this, timing] { setParam ("timing", juce::roundToInt (param ("timing")) == timing ? 0.0f : (float) timing); repaint(); };
    }
    timingKeys[0]->setTooltip ("Dotted: every step is 1.5 times the RATE, so the groove stretches across the bar line. Click again for straight.");
    timingKeys[1]->setTooltip ("Triplet: every step is two thirds of the RATE, so three steps fit where two did. Click again for straight.");
    for (auto* key : { presetMenu.get(), presetDropdown.get(), rollFrom.get(), saveKey.get(), randomKey.get(), prev.get(), next.get(), subSafe.get(),
                       nudgeEarlier.get(), nudgeLater.get() })
        addAndMakeVisible (*key);
    for (auto& key : rateKeys) addAndMakeVisible (*key);
    for (auto& key : layerKeys) addAndMakeVisible (*key);
    for (auto& key : timingKeys) addAndMakeVisible (*key);
    midiKey = std::make_unique<MidiKey> (*this, semiBold);
    addAndMakeVisible (*midiKey);
    startExternalDrag = [this] (const juce::File& file) {
        return juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, midiKey.get(),
            [safe = juce::Component::SafePointer<StutterEditor> (this)] { if (safe != nullptr) safe->midiKey->dragEnded(); });
    };

    swingLock = std::make_unique<LockButton>();
    swingLock->setToggleState (proc.lockSwing, juce::dontSendNotification);
    swingLock->onClick = [this] { proc.lockSwing = swingLock->getToggleState(); };
    addAndMakeVisible (*swingLock);
    dice = std::make_unique<DiceButton> (boldItalic);
    dice->onClick = [this] { proc.rollNewGroove(); repaint(); };
    addAndMakeVisible (*dice);

    undoKey = std::make_unique<PlateKey> ("UNDO", semiBold);
    redoKey = std::make_unique<PlateKey> ("REDO", semiBold);
    undoKey->setClickingTogglesState (false); redoKey->setClickingTogglesState (false);
    undoKey->onClick = [this] { proc.undoPattern(); repaint(); };
    redoKey->onClick = [this] { proc.redoPattern(); repaint(); };
    undoKey->setTooltip ("Undo the last complete groove edit, drag, nudge, NEW GROOVE or preset load. 64 steps; Cmd-Z stays with the host.");
    redoKey->setTooltip ("Redo the groove edit you undid.");
    addAndMakeVisible (*undoKey); addAndMakeVisible (*redoKey);
    slapSwitch = std::make_unique<SlapSwitch> (semiBold);
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "slapOn", *slapSwitch));
    addAndMakeVisible (*slapSwitch);
    lockKey = std::make_unique<PlateKey> (vfd::ui::words::sync, semiBold);
    gapsKey = std::make_unique<PlateKey> ("GAPS", semiBold);
    wideKey = std::make_unique<PlateKey> ("WIDE", semiBold);
    lockKey->setTooltip ("Sync echo time to the swing. Switch off for milliseconds.");
    gapsKey->setTooltip ("Echoes only sound while the gate is closed: call and response.");
    wideKey->setTooltip ("Offsets the right echo by 14 ms for width. The lows stay mono.");
    for (const auto& [key, id] : { std::pair { lockKey.get(), "slapLock" }, { gapsKey.get(), "slapGaps" }, { wideKey.get(), "slapWide" } }) {
        buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, *key));
        addAndMakeVisible (*key);
    }

    const auto theme = vfd::themeFor ("STUTTER-STEP");
    infoButton = std::make_unique<vfd::InfoButton> (theme, semiBold);
    infoButton->paintKey = [this, theme, face = semiBold] (juce::Graphics& g, juce::Rectangle<float> bounds, bool over, bool down) {
        // BEFORE's molded seat and lettering; shared INFO owns the light and all behaviour.
        const juce::Graphics::ScopedSaveState saved (g);
        const auto keyScale = juce::jmin (bounds.getWidth() / 96.0f, bounds.getHeight() / 38.0f);
        g.addTransform (juce::AffineTransform::scale (keyScale).translated (
            bounds.getX() + (bounds.getWidth() - 96.0f * keyScale) * 0.5f,
            bounds.getY() + (bounds.getHeight() - 38.0f * keyScale) * 0.5f));
        const juce::Rectangle<float> socket (1, 1, 94, 36);
        g.setColour (juce::Colours::black.withAlpha (0.44f));
        g.fillRoundedRectangle (socket.translated (0, 1), 11);
        g.setGradientFill (juce::ColourGradient (theme.socket.darker (0.5f), 0, 1,
                                                theme.socket.brighter (0.32f), 0, 37, false));
        g.fillRoundedRectangle (socket, 10);
        g.setColour (theme.accent.withAlpha (0.25f));
        g.drawRoundedRectangle (socket.reduced (0.5f), 10, 0.8f);
        g.setColour (juce::Colours::black.withAlpha (0.73f));
        g.fillRoundedRectangle ({ 5, 4, 86, 29 }, 8);
        const auto cap = juce::Rectangle<float> (7, down ? 7.0f : 5.0f, 82, 26);
        if (! down) {
            g.setColour (theme.keyBottom.darker (0.7f));
            g.fillRoundedRectangle (cap.translated (0, 3), 7);
        }
        const auto top = over ? theme.keyTop.brighter (0.12f) : theme.keyTop;
        g.setGradientFill (juce::ColourGradient (top, 0, cap.getY(), theme.keyBottom,
                                                0, cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 7);
        g.setColour (juce::Colours::white.withAlpha (down ? 0.30f : 0.75f));
        g.drawRoundedRectangle (cap.reduced (0.65f), 6.2f, 0.8f);
        g.setColour (theme.accent.withAlpha (0.24f));
        g.drawHorizontalLine (static_cast<int> (cap.getBottom() - 2), 15, 81);
        vfd::ui::paintHeld (g, cap, down, 7);
        g.setFont (vfd::font (face, 12.5f).withExtraKerningFactor (0.16f));
        g.setColour (theme.keyInk);
        g.drawText ("INFO", cap.translated (0, -0.3f), juce::Justification::centred, false);
        if (infoButton->hasKeyboardFocus (true)) {
            g.setColour (theme.accent);
            g.drawRoundedRectangle (socket.reduced (0.5f), 10, 1.5f);
        }
    };
    infoButton->setName ("INFO");
    infoOverlay = std::make_unique<vfd::InfoOverlay> ("STUTTER-STEP", theme, BinaryData::VfdLogo_svg, BinaryData::VfdLogo_svgSize, semiBold);
    infoButton->onClick = [this] { infoOverlay->open (infoButton.get()); };
    addAndMakeVisible (*infoButton);
    addChildComponent (*infoOverlay);

    setResizable (true, false);
    setResizeLimits (juce::roundToInt (baseWidth * 0.8f), juce::roundToInt (baseWidth * 0.8f * cropH / cropW),
                     juce::roundToInt (baseWidth * 1.5f), juce::roundToInt (baseWidth * 1.5f * cropH / cropW));
    if (auto* constrainer = getConstrainer()) constrainer->setFixedAspectRatio ((double) cropW / cropH);
    const float savedScale = proc.editorScale.load();
    const float initial = savedScale > 0 ? savedScale : 1.0f;
    setSize (juce::roundToInt (baseWidth * initial), juce::roundToInt (baseWidth * initial * cropH / cropW));
    sizeReady = true;
    lastKey = displayKey();
    startTimer (33);
    hostKeys.apply();
}

StutterEditor::~StutterEditor()
{
    stopTimer();
    removeMouseListener (this);
    buttonAttachments.clear();
    for (auto& k : knobs) { k->slider.cancelDrag(); k->attachment.reset(); }
    setLookAndFeel (nullptr);
}

void StutterEditor::addKnob (const char* id, const char* label, float cx, float cy, float rFace, float rArc, float arcW,
                             float labelY, float valueY, float labelSize, float valueSize, bool slapGroup, const char* tooltip)
{
    auto k = std::make_unique<Knob>();
    k->id = id; k->label = label; k->cx = cx; k->cy = cy; k->rFace = rFace; k->rArc = rArc; k->arcW = arcW;
    k->labelY = labelY; k->valueY = valueY; k->labelSize = labelSize; k->valueSize = valueSize; k->slapGroup = slapGroup;
    auto& s = k->slider;
    s.setName (label);
    s.setTitle (juce::String (label).substring (0, 1) + juce::String (label).substring (1).toLowerCase());
    s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    s.setRotaryParameters (startAngle, startAngle + sweep, true);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.sensitivity = rFace > 100 ? 360 : 220;
    s.setMouseDragSensitivity (s.sensitivity);
    vfd::ui::configureSlider (s);
    s.beginEdit = [this] { proc.beginPatternEdit(); };
    s.endEdit = [this] { proc.endPatternEdit(); };
    s.onValueChange = [this, &s] { if (s.editing) proc.markEdited(); idle.userInput (vfd::ui::monotonicMs()); repaint(); };
    s.setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    s.setTooltip (juce::String (tooltip) + " Shift-drag for fine moves; double-click to reset.");
    k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, s);
    if (auto* parameter = proc.apvts.getParameter (id))
        s.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
    addAndMakeVisible (s);
    knobs.push_back (std::move (k));
}

// ---------------------------------------------------------------------------------------------------------------------

juce::Rectangle<int> StutterEditor::toEditor (juce::Rectangle<float> art) const
{
    const float s = scale();
    return juce::Rectangle<float> ((art.getX() - cropX) * s, (art.getY() - cropY) * s, art.getWidth() * s, art.getHeight() * s).toNearestInt();
}

juce::Font StutterEditor::font (float height, bool italic) const
{
    return vfd::ui::textFont (italic ? boldItalic : semiBold, height, vfd::ui::minimumTextPx * cropW / baseWidth);
}

juce::Font StutterEditor::captionFont (float height) const
{
    // Screen captions keep BEFORE's exact artwork height, including requests below 10 editor px.
    return juce::Font (juce::FontOptions (semiBold).withHeight (height));
}

void StutterEditor::caption (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, float size, juce::Colour c,
                             juce::Justification j, float kerning) const
{
    g.setFont (captionFont (size).withExtraKerningFactor (kerning));
    g.setColour (c);
    g.drawText (t, r, j, false);
}

void StutterEditor::text (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, float size, juce::Colour c,
                          juce::Justification j, bool italic, float kerning) const
{
    g.setFont (font (size, italic).withExtraKerningFactor (kerning));
    g.setColour (c);
    g.drawText (t, r, j, false);
}

float StutterEditor::param (const juce::String& id) const
{
    if (auto* v = proc.apvts.getRawParameterValue (id)) return v->load();
    return 0.0f;
}

void StutterEditor::setParam (const juce::String& id, float value)
{
    idle.userInput (vfd::ui::monotonicMs());
    const StutterProcessor::PatternEdit edit (proc);
    if (auto* parameter = proc.apvts.getParameter (id)) {
        proc.markEdited();
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
        parameter->endChangeGesture();
    }
}

void StutterEditor::showPresetMenu()
{
    if (naming) return;
    constexpr int userItemBase = 1000, saveItem = 2000000000, revealItem = 2000000001;
    juce::PopupMenu menu;
    menu.setLookAndFeel (skin.get());
    juce::String folder;
    const auto groove = proc.getGrooveInfo();
    juce::PopupMenu sub;
    const auto flush = [&] { if (folder.isNotEmpty()) menu.addSubMenu (folder, sub, true, nullptr, groove.presetIndex >= 0 && folder == factoryGroove (groove.presetIndex).folder); };
    for (int i = 0; i < numFactoryGrooves; ++i) {
        const auto& f = factoryGroove (i);
        if (folder != f.folder) { flush(); folder = f.folder; sub = {}; }
        sub.addItem (i + 1, f.name, true, i == groove.presetIndex);
    }
    flush();
    // USER: every saved groove, by name.
    const auto files = StutterProcessor::userGrooveFiles();
    const int loaded = proc.userGrooveIndex();
    juce::PopupMenu user;
    juce::String currentFolder;
    juce::PopupMenu userFolder;
    const auto flushUser = [&] { if (currentFolder.isNotEmpty()) user.addSubMenu (currentFolder, userFolder); };
    for (int i = 0; i < files.size(); ++i) {
        if (files[i].getParentDirectory() == StutterProcessor::userGrooveRoot())
            user.addItem (userItemBase + i, files[i].getFileNameWithoutExtension(), true, i == loaded);
        else {
            const auto f = files[i].getParentDirectory().getFileName();
            if (f != currentFolder) { flushUser(); currentFolder = f; userFolder = {}; }
            userFolder.addItem (userItemBase + i, files[i].getFileNameWithoutExtension(), true, i == loaded);
        }
    }
    flushUser();
    if (files.isEmpty()) user.addItem (-1, "No saved grooves yet: press SAVE", false);
    menu.addSeparator();
    menu.addSubMenu ("USER", user, true, nullptr, loaded >= 0);
    menu.addSeparator();
    menu.addItem (saveItem, "Save preset...");
    menu.addItem (revealItem, "Show presets folder");
    menu.showMenuAsync (vfd::ui::menuOptions (*presetMenu),
                        [safe = juce::Component::SafePointer<StutterEditor> (this), files, keepLookAlive = skin] (int result) {
                            if (safe == nullptr || result <= 0) return;
                            if (result == saveItem) safe->beginNaming();
                            else if (result == revealItem) vfd::ui::revealPresetFolder (StutterProcessor::userGrooveRoot());
                            else if (safe->naming) return;
                            else if (result >= userItemBase) {
                                if (! safe->proc.loadUserGroove (files[result - userItemBase]))
                                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Groove not loaded",
                                        "STUTTER-STEP couldn't read " + files[result - userItemBase].getFullPathName() + ".");
                            }
                            else safe->proc.loadFactory (result - 1);
                            safe->repaint();
                        });
}

void StutterEditor::beginNaming()
{
    if (naming) return;
    naming = true;
    saveFlow = {};
    pendingSaveBytes = proc.userGrooveBytes();
    const juce::Component::SafePointer<StutterEditor> safe (this);
    const auto originalName = proc.getGrooveInfo().name;
    const auto originalFile = proc.userGrooveFileFor (originalName);
    pendingSaveFileFor = [safe, originalName, originalFile] (const juce::String& candidate) {
            if (! safe) return juce::File();
            const auto name = StutterProcessor::saveGrooveName (candidate);
            return name.equalsIgnoreCase (originalName) ? originalFile
                : originalFile.getParentDirectory().getChildFile (name + StutterProcessor::grooveExtension);
        };
    saveBackend = vfd::ui::presetFileBackend (pendingSaveFileFor,
        [safe] (const juce::String& candidate) {
            return safe && StutterProcessor::cleanGrooveName (candidate).isNotEmpty() ? safe->pendingSaveBytes : juce::MemoryBlock();
        });
    saveProblem.clear();
    nameEditor.setText (StutterProcessor::cleanGrooveName (proc.getGrooveInfo().name), false);
    nameEditor.setEnabled (true);
    nameEditor.setTooltip ("Saves the groove captured when SAVE opened. Preset browsing pauses until you finish or cancel.");
    nameEditor.setVisible (true);
    nameEditor.toFront (false);
    nameEditor.selectAll();
    if (getPeer() != nullptr) nameEditor.grabKeyboardFocus();
    saveKey->repaint();
    repaint();
}

void StutterEditor::finishNaming (bool save)
{
    if (! naming) return;
    if (save) {
        if (saveFlow.stage == vfd::ui::SaveStage::collision) return;
        saveFlow.name = StutterProcessor::cleanGrooveName (nameEditor.getText()).toStdString();
        saveFlow.submit (saveBackend);
        if (saveFlow.stage == vfd::ui::SaveStage::collision) {
            juce::PopupMenu collision;
            collision.setLookAndFeel (skin.get());
            collision.addItem (1, "Replace"); collision.addItem (2, "Save a copy"); collision.addItem (3, "Cancel");
            collision.showMenuAsync (vfd::ui::menuOptions (*saveKey).withInitiallySelectedItem (2),
                [safe = juce::Component::SafePointer<StutterEditor> (this), keepLookAlive = skin] (int result) {
                    if (safe && safe->naming) safe->chooseSaveCollision (result == 1 ? vfd::ui::CollisionChoice::replace
                        : result == 2 ? vfd::ui::CollisionChoice::copy : vfd::ui::CollisionChoice::cancel);
                });
        }
        refreshSaveFlow();
        return;
    }
    saveFlow.cancel();
    naming = false;
    saveProblem.clear();
    nameEditor.setVisible (false);
    if (isShowing()) grabKeyboardFocus();
    saveKey->repaint();
    repaint();
}

void StutterEditor::chooseSaveCollision (vfd::ui::CollisionChoice choice)
{
    saveFlow.choose (choice, saveBackend);
    refreshSaveFlow();
}

void StutterEditor::refreshSaveFlow()
{
    saveProblem = juce::String::fromUTF8 (saveFlow.reason.c_str());
    if (saveProblem.isNotEmpty() && ! saveProblem.startsWith ("Enter"))
        saveProblem += "\n" + pendingSaveFileFor (juce::String::fromUTF8 (saveFlow.name.c_str())).getFullPathName();
    saveKey->setTooltip (saveProblem.isNotEmpty() ? saveProblem : "Save this groove to USER.");
    nameEditor.setTooltip (saveProblem);
    nameEditor.setEnabled (saveFlow.stage != vfd::ui::SaveStage::collision);
    if (saveFlow.stage == vfd::ui::SaveStage::saved) {
        // Host-side state/program changes can still arrive while the name is open.
        // Save the captured subject, and rename the live groove only if it still matches.
        const bool currentIsSaved = proc.userGrooveBytes() == pendingSaveBytes;
        const auto savedName = juce::String::fromUTF8 (saveFlow.savedName.c_str());
        if (currentIsSaved) proc.didSaveUserGroove (savedName, pendingSaveFileFor (savedName));
        finishNaming (false);
        flash (currentIsSaved ? "SAVED TO USER" : "SAVED ORIGINAL GROOVE");
    }
    repaint();
}

void StutterEditor::flash (const juce::String& message)
{
    flashText = message;
    flashUntil = juce::Time::getMillisecondCounterHiRes() + 2500.0;
    repaint();
}

void StutterEditor::resized()
{
    refreshShell();
    for (auto& k : knobs) k->slider.setBounds (toEditor (k->hit()));
    lane->setBounds (toEditor (laneArt));
    const float zoom = (float) getWidth() / baseWidth;
    const auto seat = [this, zoom] (ScreenKey& key, juce::Rectangle<float> r) { key.setSeat (toEditor (r), zoom); };
    seat (*layerKeys[0], toolRowArt.withWidth (62));
    seat (*layerKeys[1], toolRowArt.withX (262).withWidth (62));
    seat (*nudgeEarlier, toolRowArt.withX (nudgeCaptionArt.getX() - 40).withWidth (36));
    seat (*nudgeLater, toolRowArt.withX (nudgeCaptionArt.getRight() + 4).withWidth (36));
    seat (*timingKeys[0], toolRowArt.withX (782).withWidth (74));
    seat (*timingKeys[1], toolRowArt.withX (860).withWidth (74));
    seat (*rollFrom, { 196, 190, 350, 30 });
    // Preserve BEFORE's name baseline. The audit's five actions fit to its right without shrinking the name.
    seat (*presetMenu, presetNameArt);
    seat (*presetDropdown, { 662, 230, 40, 38 });
    seat (*randomKey, { 708, 230, 40, 38 });
    seat (*prev, { 754, 230, 40, 38 });
    seat (*next, { 800, 230, 40, 38 });
    seat (*saveKey, { 846, 230, 88, 38 });
    nameEditor.setBounds (toEditor (presetNameArt));
    nameEditor.applyFontToAllText (font (30, true).withHeight (30.0f * scale()));
    for (int i = 0; i < (int) rateKeys.size(); ++i)
        seat (*rateKeys[(size_t) i], { 196.0f + 56.0f * (float) i, 514, 52, 32 });
    seat (*subSafe, subSafeArt);
    midiKey->setBounds (toEditor (midiArt.withSizeKeepingCentre (midiArt.getWidth(), 41)));
    swingLock->setBounds (toEditor ({ 444, 622, 41, 41 }));
    dice->setBounds (toEditor ({ 585, 662, 310, 108 }));
    undoKey->setBounds (toEditor ({ 585, 784, 100, 41 }));
    redoKey->setBounds (toEditor ({ 697, 784, 100, 41 }));
    slapSwitch->setBounds (toEditor ({ 270, 1046, 96, 41 }));
    lockKey->setBounds (toEditor ({ 178, 1104, 58, 52 }));
    gapsKey->setBounds (toEditor ({ 244, 1104, 58, 52 }));
    wideKey->setBounds (toEditor ({ 310, 1104, 58, 52 }));
    infoButton->setBounds (toEditor ({ 485, 1230, 150, 56 }));
    infoOverlay->setEditorBounds (getLocalBounds(), {baseWidth, juce::roundToInt (float(baseWidth) * cropH / cropW)});
    if (sizeReady) proc.editorScale = (float) getWidth() / baseWidth;
}

void StutterEditor::refreshShell()
{
    if (! shell.isValid() || getWidth() <= 0) return;
    const float physical = juce::jmax (1.0f, (float) juce::Component::getApproximateScaleFactorForComponent (this));
    const int w = juce::roundToInt (getWidth() * physical), h = juce::roundToInt (getHeight() * physical);
    if (scaledShell.isValid() && scaledShell.getWidth() == w && scaledShell.getHeight() == h) return;
    scaledShell = shell.getClippedImage ({ cropX, cropY, cropW, cropH }).rescaled (w, h, juce::Graphics::highResamplingQuality);
}

void StutterEditor::applyScale (float sc)
{
    setSize (juce::roundToInt (baseWidth * sc), juce::roundToInt (baseWidth * sc * cropH / cropW));
}

void StutterEditor::mouseDown (const juce::MouseEvent& e)
{
    idle.userInput (vfd::ui::monotonicMs());
    if (naming && (e.eventComponent == prev.get() || e.eventComponent == next.get() || e.eventComponent == randomKey.get()
        || e.eventComponent == presetMenu.get() || e.eventComponent == presetDropdown.get())) return;
    if (naming && e.eventComponent != saveKey.get()
        && (dynamic_cast<juce::Button*> (e.eventComponent) != nullptr || e.eventComponent == midiKey.get()))
        finishNaming (false);
    if (e.eventComponent != this || ! e.mods.isPopupMenu()) return;
    juce::PopupMenu menu;
    menu.addSectionHeader ("SIZE");
    juce::Rectangle<int> userArea { 0, 0, 1440, 900 };
    if (const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()))
        userArea = display->userBounds.toNearestInt();
    const juce::Point<int> base { baseWidth, juce::roundToInt ((double) baseWidth * cropH / cropW) };
    menu.setLookAndFeel (skin.get());
    vfd::ui::addSizeMenuItems (menu, base, userArea, juce::roundToInt ((float) getWidth() / baseWidth * 100));
    const int fit = vfd::ui::largestFittingSize (base, userArea);
    menu.showMenuAsync (vfd::ui::menuOptions (*this),
                        [safe = juce::Component::SafePointer<StutterEditor> (this), fit, keepLookAlive = skin] (int result) {
                            if (safe && result > 0) safe->applyScale ((result == 1000 ? fit : result) / 100.0f);
                        });
}

// ---------------------------------------------------------------------------------------------------------------------
// Painting (artwork coordinates)

void StutterEditor::paint (juce::Graphics& g)
{
    g.fillAll (bench);
    if (scaledShell.isValid())
        g.drawImage (scaledShell, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
    g.addTransform (juce::AffineTransform::translation ((float) -cropX, (float) -cropY).scaled (scale()));
    drawHeader (g);
    drawScreen (g);
    drawPlates (g);
    for (const auto& k : knobs) drawKnob (g, *k);
}

void StutterEditor::drawHeader (juce::Graphics& g) const
{
    const juce::Rectangle<float> mark { 240, 98, 420, 56 };
    text (g, "STUTTER-STEP", mark.translated (0, 2), 46, juce::Colour (0xff063436).withAlpha (0.6f), juce::Justification::centredLeft, true, 0.01f);
    text (g, "STUTTER-STEP", mark, 46, cream, juce::Justification::centredLeft, true, 0.01f);
    text (g, juce::String ("SWING GATE ") + juce::String::charToString (0x00B7) + " SLAP", { 590, 102, 330, 50 }, 17, badgeText,
          juce::Justification::centred, false, 0.2f);
    if (ledLevel > 0.01f) {
        const float r = 26.0f;
        g.setGradientFill ({ juce::Colour (0xfff2fffd).withAlpha (ledLevel), ledCentre.x, ledCentre.y,
                             aqua.withAlpha (0.0f), ledCentre.x + r, ledCentre.y, true });
        g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (ledCentre));
    }
}

void StutterEditor::drawScreen (juce::Graphics& g) const
{
    const auto snap = proc.snapshot();
    const auto gr = proc.getGrooveInfo();
    const bool user = gr.presetIndex < 0 && gr.user.isNotEmpty();
    const int userIndex = user ? proc.userGrooveIndex() : -1;
    const bool flashing = juce::Time::getMillisecondCounterHiRes() < flashUntil;
    // Keep the audit's short actionable SAVE errors and the full reason/path on hover.
    const juce::String counter = naming ? (saveProblem.isNotEmpty() ? (saveProblem.startsWith ("Enter") ? "Type a groove name." : "Can't write. Check folder.") : "NAME, THEN RETURN")
        : flashing ? flashText
        : gr.presetIndex >= 0 ? "FACTORY " + juce::String (gr.presetIndex + 1) + " / " + juce::String (numFactoryGrooves)
        : user ? (userIndex >= 0 ? "USER " + juce::String (userIndex + 1) + " / " + juce::String (StutterProcessor::userGrooveFiles().size()) : juce::String ("USER"))
        : "SEED " + juce::String ((int) gr.seed).paddedLeft ('0', 5);
    text (g, counter, screenHeaderArt.withX (560).withWidth (374), 15, naming || flashing ? lime : glassMuted, juce::Justification::centredRight, false, 0.14f);
    if (! naming) {
        const bool rolled = gr.presetIndex < 0 && ! user;
        const juce::String fam = rolled ? "NEW " + juce::String::charToString (0x00B7) + " " + familyName (gr.family)
                                        : user ? juce::String ("USER") : juce::String (factoryGroove (gr.presetIndex).folder);
        const auto chipColour = rolled ? lime : aqua;
        // Keep this tag at BEFORE's exact size; the general text floor enlarged both type and pill.
        const auto chipFont = juce::Font (juce::FontOptions (semiBold).withHeight (13.0f)).withExtraKerningFactor (0.16f);
        const float chipW = juce::GlyphArrangement::getStringWidth (chipFont, fam) + 18.0f;
        const juce::String marker = gr.edited ? " *" : "";
        const auto nameFont = font (34, true);
        const float nameW = juce::jmin (presetNameArt.getWidth() - 14.0f - chipW,
                                        juce::GlyphArrangement::getStringWidth (nameFont, gr.name + marker) + 4.0f);
        g.setFont (nameFont);
        g.setColour (glassText);
        const auto nameBounds = presetNameArt.withWidth (nameW);
        // Ellipsize only the name; the edited marker and family chip retain their own space.
        const float markerW = juce::GlyphArrangement::getStringWidth (nameFont, marker);
        g.drawText (gr.name, nameBounds.withTrimmedRight (markerW), juce::Justification::centredLeft, true);
        if (gr.edited) g.drawText (marker, nameBounds.withWidth (markerW).withRightX (nameBounds.getRight()), juce::Justification::centredRight, false);
        const juce::Rectangle<float> chip { 196 + nameW + 14, 236, chipW, 26 };
        g.setColour (chipColour.withAlpha (0.45f));
        g.drawRoundedRectangle (chip, 6.0f, 1.5f);
        g.setFont (chipFont);
        g.setColour (chipColour);
        g.drawText (fam, chip, juce::Justification::centred, false);
    }
    drawLanes (g, snap);
}

void StutterEditor::drawLanes (juce::Graphics& g, const StutterProcessor::Snapshot& snap) const
{
    // Under the lane: beat numbers (bar numbers when the 16 steps run past a bar) where the lane's stronger lines
    // fall, and how long the 16 steps last on the right. TIMING moves both.
    const double cycle = numSteps * StutterProcessor::stepBeats (snap.rate, snap.timing), unit = cycle <= 4.0 + 1.0e-9 ? 1.0 : 4.0;
    for (int k = 0; k * unit < cycle - 1.0e-9; ++k)
        caption (g, juce::String (k + 1), { laneArt.getX() + (float) (k * unit / cycle) * laneArt.getWidth() + 3, 418, 30, 18 }, 13, glassMuted);
    caption (g, spanText (cycle), { 814, 418, 120, 18 }, 13, snap.timing != 0 ? aqua : glassMuted, juce::Justification::centredRight, 0.14f);
    caption (g, "NUDGE", nudgeCaptionArt, 12, glassMuted, juce::Justification::centred, 0.16f);
    g.setColour (aqua.withAlpha (0.14f));
    g.fillRect (juce::Rectangle<float> (196, 482, 738, 1));
    caption (g, "RATE", { 196, 494, 100, 16 }, 12, glassMuted, juce::Justification::centredLeft, 0.16f);
    caption (g, "SUB SAFE", subSafeArt.withY (494).withHeight (16), 12, glassMuted, juce::Justification::centredLeft, 0.16f);
    caption (g, "OUTPUT", outputArt.withY (494).withHeight (16), 12, glassMuted, juce::Justification::centredLeft, 0.16f);
    caption (g, "MIDI", midiArt.withY (494).withHeight (16), 12, glassMuted, juce::Justification::centredLeft, 0.16f);
    caption (g, juce::String (juce::roundToInt (snap.bpm)) + " BPM", { meterArt.getX(), 494, 110, 16 }, 11, glassMuted, juce::Justification::centredLeft, 0.16f);
    caption (g, proc.uiPlaying.load() ? "PLAYING" : "FREE RUN", { meterArt.getRight() - 110, 494, 110, 16 }, 11,
             proc.uiPlaying.load() ? aqua : glassMuted, juce::Justification::centredRight, 0.16f);

}

void StutterEditor::drawPlates (juce::Graphics& g) const
{
    const auto snap = proc.snapshot();
    const auto embossed = [&] (const juce::String& t, juce::Rectangle<float> r, float size, juce::Colour c, juce::Justification j, bool italic, float kern) {
        text (g, t, r.translated (0, 1), size, juce::Colours::white.withAlpha (0.45f * c.getFloatAlpha()), j, italic, kern);
        text (g, t, r, size, c, j, italic, kern);
    };
    embossed ("SWING", { 250, 630, 200, 24 }, 18, ink, juce::Justification::centred, false, 0.16f);
    embossed ("STRAIGHT", { 166, 936, 110, 16 }, 14, ink.withAlpha (0.72f), juce::Justification::centredRight, false, 0.12f);
    embossed ("DRUNK", { 426, 936, 110, 16 }, 14, ink.withAlpha (0.72f), juce::Justification::centredLeft, false, 0.12f);
    // Swing value: big number, small word.
    const juce::String number = juce::String (snap.swing * 100.0, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + "%";
    const juce::String word = swingWord (snap.swing);
    const float nW = juce::GlyphArrangement::getStringWidth (font (30), number);
    const float wW = juce::GlyphArrangement::getStringWidth (font (16).withExtraKerningFactor (0.14f), word);
    const float x0 = 350.0f - (nW + 10.0f + wW) * 0.5f;
    embossed (number, { x0, 960, nW + 4, 34 }, 30, ink, juce::Justification::centredLeft, false, 0.0f);
    embossed (word, { x0 + nW + 10, 968, wW + 6, 24 }, 16, ink, juce::Justification::centredLeft, false, 0.14f);

    embossed ("SLAP", { 178, 1050, 90, 34 }, 28, ink, juce::Justification::centredLeft, true, 0.0f);
    juce::String hint = ! snap.slapOn ? "Slap is off"
                      : snap.slapLock ? "Follows swing"
                      : "Free time";
    text (g, hint, { 178, 1166, 210, 18 }, 13, juce::Colour (0xff1d4a4a));
}

float StutterEditor::knobNormalised (const Knob& k) const
{
    auto* parameter = proc.apvts.getParameter (k.id);
    if (parameter == nullptr) return 0;
    if (k.id == "slapTime" && param ("slapLock") > 0.5f)
        // LOCK has its own 10..950 ms arc; the free-time parameter remains 10..250 ms.
        return (float) (std::log (proc.snapshot().slapSeconds() / 0.01) / std::log (StutterProcessor::maxLockSeconds / 0.01));
    return parameter->getValue();
}

juce::String StutterEditor::knobValueText (const Knob& k) const
{
    const float v = param (k.id);
    if (k.id == "output") return (v > 0.04f ? "+" : v < -0.04f ? juce::String::fromUTF8 ("−") : juce::String()) + juce::String (std::abs (v), 1) + " dB";
    if (k.id == "length" || k.id == "slapFeedback" || k.id == "slapMix") return percent (v / 100.0);
    if (k.id == "smooth") return juce::String (v, v < 10 ? 1 : 0) + " ms";
    if (k.id == "depth") {
        if (v >= 99.5f) return "FULL";
        if (v < 0.5f) return "NONE";
        return juce::String::fromUTF8 ("\xe2\x88\x92") + juce::String (juce::roundToInt (-juce::Decibels::gainToDecibels (StutterProcessor::closedGain (v / 100.0)))) + " dB";
    }
    if (k.id == "slapTime") return juce::String (juce::roundToInt (param ("slapLock") > 0.5f ? proc.snapshot().slapSeconds() * 1000.0 : v)) + " ms";
    if (k.id == "slapTone") return hertz (StutterProcessor::toneHz (v / 100.0));
    return {};
}

void StutterEditor::drawKnob (juce::Graphics& g, const Knob& k) const
{
    if (k.id == "output") {
        const auto r = outputArt.reduced (1);
        const bool focus = k.slider.hasKeyboardFocus (true);
        g.setColour (keyFill.withAlpha (0.8f));
        g.fillRoundedRectangle (r, 7);
        g.setColour (aqua.withAlpha (focus ? 0.9f : k.slider.isMouseOverOrDragging() ? 0.6f : 0.26f));
        g.drawRoundedRectangle (r, 7, focus ? 2.0f : 1.5f);
        text (g, knobValueText (k), r, 16, glassText, juce::Justification::centred);
        vfd::ui::paintHeld (g, r, k.slider.isMouseButtonDown());
        return;
    }
    const bool dim = k.slapGroup && param ("slapOn") < 0.5f;
    const float n = juce::jlimit (0.0f, 1.0f, knobNormalised (k));
    const float angle = startAngle + sweep * n;
    juce::Path arc;
    arc.addCentredArc (k.cx, k.cy, k.rArc, k.rArc, 0, startAngle, juce::jmax (startAngle + 0.01f, angle), true);
    const float arcAlpha = dim ? 0.25f : 1.0f;
    const auto arcColour = k.id == "slapTime" && param ("slapLock") > 0.5f ? lime : aqua;
    g.setColour (arcColour.withAlpha (0.25f * arcAlpha));
    g.strokePath (arc, juce::PathStrokeType (k.arcW * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (arcColour.withAlpha (arcAlpha));
    g.strokePath (arc, juce::PathStrokeType (k.arcW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const auto at = [&] (float r) { return juce::Point<float> (k.cx + r * std::sin (angle), k.cy - r * std::cos (angle)); };
    g.setColour (pointerInk.withAlpha (dim ? 0.5f : 1.0f));
    g.drawLine ({ at (k.rFace * 0.3f), at (k.rFace * 0.84f) }, juce::jmax (4.0f, k.rFace * 0.085f));
    if (k.slider.hasKeyboardFocus (true)) {
        g.setColour (aqua);
        g.drawEllipse (k.hit().reduced (2.0f), 3.0f);
    }
    if (k.labelY > 0) {
        const float a = dim ? 0.45f : 1.0f;
        const float labelHeight = juce::jmax (15.0f, k.labelSize);
        const float valueHeight = juce::jmax (15.0f, k.valueSize);
        const float halfWidth = 90.0f;
        text (g, k.label, { k.cx - halfWidth, k.labelY + 1, 2 * halfWidth, labelHeight + 4 }, k.labelSize, juce::Colours::white.withAlpha (0.45f * a), juce::Justification::centred, false, 0.16f);
        text (g, k.label, { k.cx - halfWidth, k.labelY, 2 * halfWidth, labelHeight + 4 }, k.labelSize, ink.withAlpha (a), juce::Justification::centred, false, 0.16f);
        text (g, knobValueText (k), { k.cx - halfWidth, k.valueY, 2 * halfWidth, valueHeight + 4 }, k.valueSize, ink.withAlpha (a), juce::Justification::centred);
    }
}

// ---------------------------------------------------------------------------------------------------------------------

std::uint64_t StutterEditor::displayKey() const
{
    std::uint64_t h = 1469598103934665603ull;
    const auto mix = [&h] (std::uint64_t v) { h ^= v; h *= 1099511628211ull; };
    for (auto* parameter : proc.getParameters())
        mix ((std::uint64_t) juce::roundToInt (parameter->getValue() * 100000.0f));
    mix (proc.grooveRevision.load());
    mix ((std::uint64_t) (proc.rollFrom + 2));
    mix ((std::uint64_t) (proc.editLayer.load() + 11));
    mix (proc.uiPlaying.load() ? 1 : 0);
    mix ((std::uint64_t) juce::roundToInt (proc.uiBpm.load() * 10.0));
    mix (juce::Time::getMillisecondCounterHiRes() < flashUntil ? 3 : naming ? 5 : 7);
    mix ((std::uint64_t) flashText.hashCode64());
    return h;
}

void StutterEditor::timerCallback()
{
    const auto now = vfd::ui::monotonicMs();
    const int interval = idle.pollIntervalMs (isShowing());
    if (getTimerInterval() != interval) startTimer (interval);
    const bool moving = idle.markersMoving (proc.audioActivity, now);
    const float oldLed = ledLevel;
    proc.peakLeft.consume(); proc.peakRight.consume();
    const double oldPosition = displayedPosition;
    if (moving) displayedPosition = proc.uiPosition.load();
    const float closed = StutterProcessor::closedGain (param ("depth") / 100.0f);
    if (moving) ledLevel = closed >= 0.999f ? 0.35f : juce::jlimit (0.0f, 1.0f, (proc.uiGate.load() - closed) / (1.0f - closed));
    if (param ("bypass") > 0.5f || ! moving) ledLevel = 0;
    if (swingLock->getToggleState() != proc.lockSwing) swingLock->setToggleState (proc.lockSwing, juce::dontSendNotification);
    undoKey->setEnabled (proc.undoCount() > 0); redoKey->setEnabled (proc.redoCount() > 0);
    lane->updateTooltip();
    const auto key = displayKey();
    if (key != lastKey) {
        lastKey = key;
        idle.userInput (now);
        const auto gr = proc.getGrooveInfo();
        const int user = proc.userGrooveIndex();
        const auto files = StutterProcessor::userGrooveFiles();
        const auto folder = gr.presetIndex >= 0 ? juce::String (factoryGroove (gr.presetIndex).folder)
            : user >= 0 ? "USER / " + files[user].getRelativePathFrom (StutterProcessor::userGrooveRoot()) : juce::String ("NEW GROOVE");
        const auto tip = vfd::ui::presetTooltip (gr.name, folder);
        presetMenu->setTooltip (tip); presetDropdown->setTooltip (tip);
        repaint();
    } else {
        if (std::bit_cast<std::uint64_t> (oldPosition) != std::bit_cast<std::uint64_t> (displayedPosition)) lane->repaint();
        if (std::bit_cast<std::uint32_t> (oldLed) != std::bit_cast<std::uint32_t> (ledLevel)) repaint (toEditor ({ ledCentre.x - 30, ledCentre.y - 30, 60, 60 }));
    }
}
