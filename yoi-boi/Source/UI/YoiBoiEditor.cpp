#include "YoiBoiEditor.h"
#include "WindowActions.h"
#include "BinaryData.h"
#include "VfdInfo.h"
#include "VfdHostKeys.h"
#include "VfdUiKit.h"
#include "SuiteUiPolicy.h"
#include <array>
#include <cmath>

namespace yoiboi
{
namespace
{
constexpr int designWidth = 1080, artworkHeight = 720, designHeight = 764;
// The artwork uses the original mockup coordinates. The editor shows just the device: this rectangle sits on
// the shell's own edges (Assets/HandheldShell-fullbleed.png, whose corners were tightened to match), so the
// device meets the host window on every side.
constexpr int shellX = 12, shellY = 20, shellWidth = 1055, shellHeight = 717;
constexpr int infoBandTop = 665, infoBandHeight = 44;
const juce::Colour lavender { 0xffb7a2e5 }, cream { 0xffeee8ff }, ink { 0xff10122e };
const juce::Colour cobalt { 0xff202b88 }, cyan { 0xff65e8f2 }, lime { 0xffd7f76c };
const juce::Colour midnight { 0xff071343 }, electricBlue { 0xff073fc5 }, shellPurple { 0xff7768c4 };
const juce::StringArray vowels { "EE", "EH", "AH", "OH", "OO" };
#ifdef JucePlugin_VersionString
constexpr const char* versionString = JucePlugin_VersionString;
#else
constexpr const char* versionString = YOIBOI_VERSION_STRING; // non-plugin builds (tests)
#endif

// Host keys (../shared/VfdHostKeys.h): no control takes keyboard focus, by a click or by Tab, so a click
// never leaves a focus ring and space, Return, Tab and letters always reach the host. The arrows belong
// to the editor itself, for presets. vfd::HostKeys::apply() repeats this for every control once the
// editor is built.
void leaveKeysToHost (juce::Component& component)
{
    component.setWantsKeyboardFocus (false);
    component.setMouseClickGrabsKeyboardFocus (false);
}

juce::Typeface::Ptr chakraFace()
{
    static auto face = juce::Typeface::createSystemTypefaceFor(BinaryData::ChakraPetchSemiBold_ttf,
                                                               BinaryData::ChakraPetchSemiBold_ttfSize);
    return face;
}
// Small-key hit geometry is separate from the painted cap. Cells are explicitly disjoint below.
juce::Rectangle<int> buttonArt(const juce::Button& b)
{
    const auto& props = b.getProperties();
    return {int(props.getWithDefault("seatX", 0)), int(props.getWithDefault("seatY", 0)),
            int(props.getWithDefault("seatW", b.getWidth())), int(props.getWithDefault("seatH", b.getHeight()))};
}
void seatButton(juce::Button& b, juce::Rectangle<int> art)
{
    const auto hit = art.withSizeKeepingCentre(juce::jmax(27, art.getWidth()), juce::jmax(27, art.getHeight()));
    b.setBounds(hit);
    b.getProperties().set("seatX", art.getX() - hit.getX()); b.getProperties().set("seatY", art.getY() - hit.getY());
    b.getProperties().set("seatW", art.getWidth()); b.getProperties().set("seatH", art.getHeight());
}
struct HeldCap
{
    juce::Graphics& g; juce::Rectangle<float> art; bool down;
    ~HeldCap() { vfd::ui::paintHeld(g, art, down); }
};

juce::Font font(float size, bool bold = false, bool italic = false)
{
    juce::ignoreUnused(bold);
    static auto typeface = juce::Typeface::createSystemTypefaceFor(BinaryData::ChakraPetchSemiBold_ttf,
                                                                    BinaryData::ChakraPetchSemiBold_ttfSize);
    auto result = vfd::ui::textFont(typeface, size);
    result.setItalic(italic);
    return result;
}

juce::Font displayFont(float size)
{
    static auto typeface = juce::Typeface::createSystemTypefaceFor(BinaryData::ChakraPetchBoldItalic_ttf,
                                                                    BinaryData::ChakraPetchBoldItalic_ttfSize);
    return vfd::ui::textFont(typeface, size);
}

void text(juce::Graphics& g, const juce::String& value, juce::Rectangle<int> bounds,
          float size, juce::Colour colour, bool bold = false,
          juce::Justification alignment = juce::Justification::centredLeft)
{
    g.setColour(colour);
    vfd::ui::drawLabel(g, value, {}, bounds.toFloat(), font(size, bold), alignment);
}

class ParameterValueLabel final : public juce::Label
{
public:
    explicit ParameterValueLabel(juce::Slider& control) : slider(control) {}
    void mouseDown(const juce::MouseEvent& event) override
    {
        forwarding = !isBeingEdited() && event.getNumberOfClicks() < 2;
        if (forwarding) slider.mouseDown(event.getEventRelativeTo(&slider));
        else juce::Label::mouseDown(event);
    }
    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (forwarding) slider.mouseDrag(event.getEventRelativeTo(&slider));
        else juce::Label::mouseDrag(event);
    }
    void mouseUp(const juce::MouseEvent& event) override
    {
        const bool forward = forwarding;
        forwarding = false; // Ending LENGTH's drag may rebuild/delete this value label.
        if (forward) slider.mouseUp(event.getEventRelativeTo(&slider));
        else juce::Label::mouseUp(event);
    }
    void mouseDoubleClick(const juce::MouseEvent& event) override
    {
        if (!event.mods.isPopupMenu()) showEditor();
    }
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override {}
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return createIgnoredAccessibilityHandler(*this);
    }
private:
    bool forwarding = false;
    juce::Slider& slider;
};

class Theme final : public vfd::ui::MenuLookAndFeel
{
public:
    Theme() : MenuLookAndFeel(ink, cyan, chakraFace())
    {
        setColour(juce::Slider::textBoxTextColourId, ink);
        setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour(juce::Slider::textBoxHighlightColourId, cyan.withAlpha(0.45f));
        setColour(juce::ComboBox::backgroundColourId, cobalt.darker(0.45f));
        setColour(juce::ComboBox::textColourId, cream);
        setColour(juce::ComboBox::outlineColourId, cream.withAlpha(0.25f));
        setColour(juce::ComboBox::arrowColourId, cyan);
        setColour(juce::PopupMenu::backgroundColourId, ink);
        setColour(juce::PopupMenu::textColourId, cream);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, cobalt);
        setColour(juce::PopupMenu::highlightedTextColourId, cyan);
        setColour(juce::TextEditor::backgroundColourId, ink.withAlpha(0.7f));
        setColour(juce::TextEditor::textColourId, cream);
        setColour(juce::TextEditor::outlineColourId, cream.withAlpha(0.28f));
        setColour(juce::TextEditor::focusedOutlineColourId, cyan);
        setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        setColour(juce::TooltipWindow::backgroundColourId, ink);
        setColour(juce::TooltipWindow::textColourId, cream);
        setColour(juce::TooltipWindow::outlineColourId, cyan.withAlpha(0.45f));
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&,
                              bool highlighted, bool down) override
    {
        juce::Graphics::ScopedSaveState scope(g);
        const auto art = buttonArt(b);
        const HeldCap held {g, art.toFloat(), down};
        auto r = art.toFloat().reduced(2.0f);
        const auto dark = static_cast<bool>(b.getProperties().getWithDefault("dark", false));
        const auto role = b.getProperties().getWithDefault("role", juce::String()).toString();
        const auto active = b.getToggleState();
        if (role == "presetName") return;
        if (role == "favorite" || role == "sync" || role == "randomPreset")
        {
            if (highlighted || b.hasKeyboardFocus(true))
            {
                g.setColour(cyan.withAlpha(0.22f));
                g.fillRoundedRectangle(r, 7);
            }
            return;
        }
        if (role == "utility")
        {
            g.setColour(midnight.withAlpha(down ? 0.30f : 0.17f));
            g.fillRoundedRectangle(r, 7.0f);
            g.setColour((highlighted || b.hasKeyboardFocus(true) ? cyan : cream).withAlpha(0.7f));
            g.drawRoundedRectangle(r, 7.0f, 0.9f);
            return;
        }
        if (role == "primary" || role == "mutate" || role == "history" || role == "preview")
        {
            const auto corner = role == "primary" ? 25.0f : 16.0f;
            if (down || active || (highlighted && b.isEnabled()))
            {
                g.setColour((down ? midnight : role == "preview" ? cyan : juce::Colours::white)
                                .withAlpha(down ? 0.12f : 0.17f));
                g.fillRoundedRectangle(r.reduced(5), corner);
            }
            if (b.hasKeyboardFocus(true))
            {
                g.setColour(role == "preview" ? cyan : midnight);
                g.drawRoundedRectangle(r.reduced(5), corner, 1.7f);
            }
            return; // The physical cap and its lighting are part of the shell artwork.
        }
        if (role == "tab" && ! active)
        {
            if (highlighted || b.hasKeyboardFocus(true))
            {
                g.setColour(cream.withAlpha(0.12f));
                g.fillRoundedRectangle(r, 9);
            }
            return;
        }
        auto top = dark ? cobalt.brighter(0.20f) : cream.brighter(role == "primary" ? 0.34f : 0.15f);
        auto bottom = dark ? midnight.brighter(0.25f) : role == "primary" ? cream.brighter(0.04f) : lavender.brighter(0.18f);
        if (active) { top = cream.brighter(0.12f); bottom = cyan.brighter(0.27f); }
        if (highlighted && b.isEnabled()) { top = top.brighter(0.12f); bottom = bottom.brighter(0.08f); }
        const float opacity = b.isEnabled() ? 1.0f : 0.45f;
        if (down) r.translate(0, 1);
        const float corner = role == "primary" ? 27.0f : 12.0f;
        g.setColour(midnight.withAlpha((role == "primary" ? 0.35f : 0.26f) * opacity));
        g.fillRoundedRectangle(r.translated(0, role == "primary" ? 6.0f : 4.0f), corner);
        g.setColour((dark ? cyan : cream).withAlpha((role == "primary" ? 0.52f : 0.23f) * opacity));
        g.fillRoundedRectangle(r.expanded(role == "primary" ? 3.0f : 1.0f), corner + 3.0f);
        g.setGradientFill(juce::ColourGradient(top.withMultipliedAlpha(opacity), r.getTopLeft(),
                                              bottom.withMultipliedAlpha(opacity), r.getBottomLeft(), false));
        g.fillRoundedRectangle(r, corner);
        if (role == "primary")
        {
            g.setGradientFill(juce::ColourGradient(cream.withAlpha(0.73f * opacity), r.getTopLeft(),
                                                  cream.withAlpha(0.0f), { r.getCentreX(), r.getCentreY() }, false));
            g.fillRoundedRectangle(r.reduced(4), corner - 4);
        }
        g.setColour(cream.withAlpha((dark ? 0.23f : 0.95f) * opacity));
        g.drawRoundedRectangle(r.reduced(1.0f), corner - 1.0f, role == "primary" ? 2.5f : 1.5f);
        g.setColour((dark ? cyan : cream).withAlpha(0.42f * opacity));
        g.drawRoundedRectangle(r.reduced(5), juce::jmax(5.0f, corner - 5.0f), 1.0f);
        if (b.hasKeyboardFocus(true))
        {
            g.setColour(dark ? cyan : ink);
            g.drawRoundedRectangle(r.reduced(3), corner - 3, 2);
        }
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool down) override
    {
        juce::Graphics::ScopedSaveState scope(g);
        const auto art = buttonArt(b);
        g.addTransform(juce::AffineTransform::translation(float(art.getX()), float(art.getY())));
        const auto area = juce::Rectangle<int>(0, 0, art.getWidth(), art.getHeight());
        const auto dark = static_cast<bool>(b.getProperties().getWithDefault("dark", false));
        const auto size = static_cast<float>(b.getProperties().getWithDefault("fontSize", 18.0f));
        const auto role = b.getProperties().getWithDefault("role", juce::String()).toString();
        g.setFont(static_cast<bool>(b.getProperties().getWithDefault("italic", false))
                      ? displayFont(size) : font(size, true));
        auto colour = dark && ! b.getToggleState() ? cream : midnight;
        g.setColour(colour);
        auto label = area.reduced(6).translated(0, down ? 1 : 0);
        if (b.getButtonText().contains(" / ") && b.getTitle() == "Bounce variations") g.setFont(font(11));
        if (role == "utility" && b.getButtonText().startsWith("SIZE ")) g.setFont(font(size));
        if (role == "presetName")
        {
            const bool hero = bool(b.getProperties().getWithDefault("hero", false));
            const bool libraryHeading = bool(b.getProperties().getWithDefault("libraryHeading", false));
            g.setFont(hero ? displayFont(ui::heroNamePx) : font(libraryHeading ? ui::libraryTitlePx : ui::compactNamePx, true));
            g.setColour(hero ? cyan.brighter(0.15f) : cyan);
            const bool modHeading = bool(b.getProperties().getWithDefault("modHeading", false));
            const auto title = libraryHeading ? juce::String("YOUR SOUNDS") : modHeading
                ? ui::modPresetHeading(b.getProperties()["patchName"].toString(), bool(b.getProperties()["dirty"]),
                                       g.getCurrentFont(), float(area.getWidth())) : b.getButtonText();
            if (hero) g.drawFittedText(title, area, juce::Justification::centredLeft, 1, 1.0f);
            else g.drawText(title, area, juce::Justification::centredLeft, false);
            return;
        }
        if (role == "utility" && b.getButtonText() == "CLOSE")
        {
            const auto c = area.toFloat().getCentre();
            g.setColour(cream.withAlpha(b.isEnabled() ? 1.0f : 0.4f));
            g.drawLine(c.x - 3.5f, c.y - 3.5f, c.x + 3.5f, c.y + 3.5f, 1.6f);
            g.drawLine(c.x + 3.5f, c.y - 3.5f, c.x - 3.5f, c.y + 3.5f, 1.6f);
            return;
        }
        if (role == "favorite")
        {
            juce::Path star;
            star.addStar(area.toFloat().getCentre(), 5, 6.0f, 13.0f, 0.0f);
            g.setColour(b.getToggleState() ? lime : cyan);
            if (b.getToggleState()) g.fillPath(star);
            g.strokePath(star, juce::PathStrokeType(1.6f));
            return;
        }
        if (role == "randomPreset")
        {
            // Saved content always uses shuffle; only NEW has a die.
            vfd::ui::drawShuffle(g, area.toFloat().reduced(5), down ? lime : cyan);
            return;
        }
        if (role == "sync")
        {
            const juce::Point<float> c { 12.0f, area.getHeight() * 0.5f };
            if (b.getToggleState())
            {
                for (int radius = 16; radius >= 7; --radius)
                {
                    g.setColour(lime.withAlpha(0.025f));
                    g.fillEllipse(c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
                }
                g.setGradientFill(juce::ColourGradient(juce::Colours::white, c.x - 3, c.y - 4,
                                                       lime, c.x + 5, c.y + 7, false));
                g.fillEllipse(c.x - 7.5f, c.y - 7.5f, 15, 15);
            }
            label.removeFromLeft(25);
            g.setColour(midnight);
            g.drawText("SYNC", label, juce::Justification::centred, false);
            return;
        }
        if (role == "primary")
        {
            vfd::ui::drawDie(g, juce::Rectangle<float>(43, 43).withCentre({area.getWidth() * .5f, 48.0f}), lime, midnight);
            label = { 8, area.getHeight() - 55, area.getWidth() - 16, 39 };
        }
        else if (role == "mutate")
        {
            vfd::ui::drawMutate(g, {25, 17, 28, 28}, colour);
            label.removeFromLeft(47);
        }
        else if (role == "history")
        {
            const bool reverse = b.getButtonText() == "REDO";
            const float cx = area.getWidth() * 0.5f, cy = 18.0f;
            juce::Path arrow;
            arrow.startNewSubPath(cx + 12, cy + 12); arrow.lineTo(cx + 12, cy + 7);
            arrow.quadraticTo(cx + 12, cy, cx + 3, cy); arrow.lineTo(cx - 12, cy);
            arrow.lineTo(cx - 5, cy - 7);
            arrow.startNewSubPath(cx - 12, cy); arrow.lineTo(cx - 5, cy + 7);
            if (reverse) arrow.applyTransform(juce::AffineTransform(-1, 0, cx * 2, 0, 1, 0));
            g.strokePath(arrow, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            label = { 4, area.getHeight() - 28, area.getWidth() - 8, 23 };
        }
        else if (role == "preview")
        {
            const float x = 18.0f, y = area.getHeight() * 0.5f;
            juce::Path icon;
            if (b.getToggleState()) icon.addRoundedRectangle(x - 4, y - 5, 10, 10, 1.5f);
            else { icon.startNewSubPath(x - 4, y - 6); icon.lineTo(x + 6, y); icon.lineTo(x - 4, y + 6); icon.closeSubPath(); }
            g.fillPath(icon);
            label.removeFromLeft(19);
        }
        else if (role == "filter")
        {
            label = { 24, 0, area.getWidth() - 29, area.getHeight() };
            g.setColour(b.getToggleState() ? cobalt : cyan.withAlpha(0.85f));
            g.fillEllipse(9.0f, area.getHeight() * 0.5f - 2.5f, 5.0f, 5.0f);
        }
        else if (role == "chip") label = { 3, 0, area.getWidth() - 6, area.getHeight() };
        else if (role == "recent") label = { 10, 0, area.getWidth() - 19, area.getHeight() };
        g.setColour(colour);
        if (bool(b.getProperties().getWithDefault("randomExcluded", false))
            && !bool(b.getProperties().getWithDefault("captionLock", false))
            && !bool(b.getProperties().getWithDefault("lockInPadding", false))) label.removeFromRight(13);
        vfd::ui::drawLabel(g, b.getButtonText(), {}, label.toFloat(), g.getCurrentFont(),
                         role == "recent" ? juce::Justification::centredLeft : juce::Justification::centred);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float value,
                          float start, float end, juce::Slider& slider) override
    {
        const juce::Point<float> centre { x + width * 0.5f, y + height * 0.5f };
        constexpr float radius = 54.5f;
        // The cap is in the photographic shell. Only its live ring and pointer are drawn here.
        for (int segment = 0; segment < 3; ++segment)
        {
            const float from = start + (end - start) * segment / 3.0f + 0.035f;
            const float to = start + (end - start) * (segment + 1) / 3.0f - 0.035f;
            juce::Path arc;
            arc.addCentredArc(centre.x, centre.y, radius, radius, 0, from, to, true);
            g.setColour(cobalt.withAlpha(0.58f));
            g.strokePath(arc, juce::PathStrokeType(5.5f));
            const float progressEnd = juce::jlimit(from, to, start + (end - start) * value);
            if (progressEnd > from)
            {
                juce::Path progress;
                progress.addCentredArc(centre.x, centre.y, radius, radius, 0, from, progressEnd, true);
                g.setColour(cobalt.withAlpha(0.55f));
                g.strokePath(progress, juce::PathStrokeType(5.5f));
            }
        }
        const auto angle = start + (end - start) * value;
        juce::Path pointer;
        pointer.startNewSubPath(centre.x + std::sin(angle) * 20, centre.y - std::cos(angle) * 20);
        pointer.lineTo(centre.x + std::sin(angle) * 36, centre.y - std::cos(angle) * 36);
        g.setColour(cream.withAlpha(0.7f));
        g.strokePath(pointer, juce::PathStrokeType(6.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                     juce::AffineTransform::translation(0, 1.2f));
        g.setColour(midnight);
        g.strokePath(pointer, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (slider.hasKeyboardFocus(true))
        {
            g.setColour(cyan);
            g.drawEllipse(centre.x - 48, centre.y - 48, 96, 96, 1.8f);
        }
    }

    void drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                          juce::Slider::SliderStyle, juce::Slider& slider) override
    {
        if (static_cast<bool>(slider.getProperties().getWithDefault("valueOnly", false))) return;
        if (static_cast<bool>(slider.getProperties().getWithDefault("modBar", false)))
        {
            // MOD page: a recessed glass pill with a cyan fill, matching the screen's wells.
            const auto r = slider.getLocalBounds().toFloat().reduced(0.5f, 1.0f);
            const float opacity = slider.isEnabled() ? 1.0f : 0.4f;
            g.setColour(midnight.withAlpha(0.55f * opacity));
            g.fillRoundedRectangle(r, r.getHeight() * 0.5f);
            const bool bipolar = static_cast<bool>(slider.getProperties().getWithDefault("bipolar", false));
            const float origin = bipolar ? r.getCentreX() : r.getX();
            const float fillFrom = juce::jmin(origin, pos), fillTo = juce::jmax(origin, pos);
            if (fillTo - fillFrom > 0.5f)
            {
                juce::Graphics::ScopedSaveState clip(g);
                juce::Path pill; pill.addRoundedRectangle(r, r.getHeight() * 0.5f);
                g.reduceClipRegion(pill);
                g.setGradientFill(juce::ColourGradient(cyan.withAlpha(0.55f * opacity), fillFrom, r.getY(),
                                                       electricBlue.withAlpha(0.45f * opacity), fillFrom, r.getBottom(), false));
                g.fillRect(juce::Rectangle<float>(fillFrom, r.getY(), fillTo - fillFrom, r.getHeight()));
            }
            g.setColour((slider.hasKeyboardFocus(true) ? cyan : cream).withAlpha(0.32f * opacity));
            g.drawRoundedRectangle(r, r.getHeight() * 0.5f, 1.0f);
            return;
        }
        auto mid = static_cast<float>(y) + h * 0.5f;
        g.setColour(cream.withAlpha(0.22f));
        g.fillRoundedRectangle(static_cast<float>(x), mid - 2, static_cast<float>(w), 4, 2);
        g.setColour(cyan);
        g.fillRoundedRectangle(static_cast<float>(x), mid - 2, juce::jmax(0.0f, pos - x), 4, 2);
        g.setColour(cream);
        g.fillEllipse(pos - 6, mid - 6, 12, 12);
    }

    juce::Font getTextButtonFont(juce::TextButton&, int h) override { return font(juce::jmin(15.0f, h * 0.6f), true); }
    juce::Font getComboBoxFont(juce::ComboBox& box) override { return font(bool(box.getProperties().getWithDefault("compactText", false)) || box.getHeight() <= 25 ? 13.0f : 16.0f, true); }
    void drawComboBox(juce::Graphics& g, int width, int height, bool down, int bx, int by, int bw, int bh, juce::ComboBox& box) override
    {
        juce::LookAndFeel_V4::drawComboBox(g, width, height, down, bx, by, bw, bh, box);
        vfd::ui::paintHeld(g, box.getLocalBounds().toFloat(), down);
    }
    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override
    {
        juce::LookAndFeel_V4::positionComboBoxText(box, label);
        label.setMinimumHorizontalScale(1);
        if (bool(box.getProperties().getWithDefault("randomExcluded", false))
            && !bool(box.getProperties().getWithDefault("captionLock", false)))
            label.setBounds(label.getBounds().withTrimmedRight(12));
    }
    juce::Font getLabelFont(juce::Label& l) override { return l.getFont(); }
    void drawLabel(juce::Graphics& g, juce::Label& label) override
    {
        if (label.isBeingEdited()) return;
        g.setColour(label.findColour(juce::Label::backgroundColourId)); g.fillRect(label.getLocalBounds());
        if (bool(label.getProperties().getWithDefault("valuePlate", false)))
        {
            g.setColour(label.findColour(juce::Label::outlineColourId));
            g.drawRect(label.getLocalBounds(), 1);
        }
        g.setColour(label.findColour(juce::Label::textColourId));
        g.setFont(label.getFont());
        const auto area = label.getBorderSize().subtractedFrom(label.getLocalBounds()).toFloat();
        // The complete formatted value is centred as one phrase, as on the original plates.
        g.drawText(label.getText(), area, label.getJustificationType(), false);
    }

    juce::Label* createSliderTextBox(juce::Slider& slider) override
    {
        std::unique_ptr<juce::Label> original(juce::LookAndFeel_V4::createSliderTextBox(slider));
        auto* label = new ParameterValueLabel(slider);
        original->copyAllExplicitColoursTo(*label);
        label->setJustificationType(juce::Justification::centred);
        label->setKeyboardType(juce::TextInputTarget::decimalKeyboard);
        const bool macro = static_cast<bool>(slider.getProperties().getWithDefault("macro", false));
        const bool modBar = static_cast<bool>(slider.getProperties().getWithDefault("modBar", false));
        label->setFont(modBar ? ui::modValueFont() : font(macro ? ui::macroValuePx : ui::stripValuePx));
        label->setMinimumHorizontalScale(1);
        label->setEditable(false, true, false);
        if (modBar)
        {
            label->setColour(juce::Label::textColourId, cream);
            label->setBorderSize(juce::BorderSize<int>(1, 5, 1, 5));
        }
        if (bool(slider.getProperties().getWithDefault("shapeValue", false)))
        {
            label->getProperties().set("valuePlate", true);
            label->setColour(juce::Label::backgroundColourId, midnight.withAlpha(0.55f));
            label->setColour(juce::Label::outlineColourId, cream.withAlpha(0.4f));
        }
        return label;
    }
    juce::Slider::SliderLayout getSliderLayout(juce::Slider& slider) override
    {
        if (! static_cast<bool>(slider.getProperties().getWithDefault("macro", false)))
            return juce::LookAndFeel_V4::getSliderLayout(slider);
        juce::Slider::SliderLayout layout;
        layout.sliderBounds = { 0, 0, slider.getWidth(), 119 };
        layout.textBoxBounds = { 0, 132, slider.getWidth(), 27 };
        return layout;
    }
};

class LockButton final : public juce::Button
{
public:
    explicit LockButton(const juce::String& name) : Button(name) { setTitle(name); setClickingTogglesState(true); leaveKeysToHost(*this); }
    void paintButton(juce::Graphics& g, bool, bool down) override
    {
        if (getToggleState() || bool(getProperties().getWithDefault("parameterLocked", false)))
        {
            g.setColour(ink); g.fillPath(ui::macroLockGlyph());
            g.setColour(cyan); g.fillEllipse(14.8f, 18, 2.4f, 2.4f);
        }
        vfd::ui::paintHeld(g, getLocalBounds().toFloat(), down);
    }
};

template <typename Base>
class ParameterControl : public Base
{
public:
    std::function<void()> onContextMenu;
    void paintOverChildren(juce::Graphics& g) override
    {
        Base::paintOverChildren(g);
        if (static_cast<bool>(this->getProperties().getWithDefault("randomExcluded", false)))
        {
            if (!static_cast<bool>(this->getProperties().getWithDefault("captionLock", false)))
                vfd::ui::drawPadlock(g, {float(this->getWidth() - (std::is_base_of_v<juce::Button, Base> ? 13 : 28)), float(this->getHeight()) * .5f - 5}, true, cyan);
        }
    }
    void mouseDown(const juce::MouseEvent& event) override
    {
        contextClick = event.mods.isPopupMenu();
        if (contextClick) { if (onContextMenu) onContextMenu(); return; }
        Base::mouseDown(event);
    }
    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (! contextClick) Base::mouseDrag(event);
    }
    void mouseUp(const juce::MouseEvent& event) override
    {
        if (! contextClick) Base::mouseUp(event);
        contextClick = false;
    }
private:
    bool contextClick = false;
};

using ParameterButton = ParameterControl<juce::TextButton>;
using ParameterCombo = ParameterControl<juce::ComboBox>;

class FocusedSlider final : public ParameterControl<juce::Slider>
{
public:
    FocusedSlider() { setPopupMenuEnabled(false); leaveKeysToHost(*this); }
    // True between the drag start and end sent to attachments, i.e. while a host gesture is open.
    // Knobs never take keyboard focus (the arrows step presets), so only the mouse drags them.
    bool isDragGestureActive() const noexcept { return dragDepth > 0; }
    void startedDragging() override { ++dragDepth; }
    void stoppedDragging() override { dragDepth = juce::jmax(0, dragDepth - 1); }
    // JUCE makes the value box focusable again whenever it becomes editable (enabling the slider, a new
    // look); keep it a mouse target. Its typing field, made when you click the value, still gets the keys.
    void enablementChanged() override { ParameterControl<juce::Slider>::enablementChanged(); leaveTextBoxToHost(); }
    void lookAndFeelChanged() override
    {
        ParameterControl<juce::Slider>::lookAndFeelChanged();
        valueLook = &getLookAndFeel();
        leaveTextBoxToHost();
    }
    void parentHierarchyChanged() override
    {
        ParameterControl<juce::Slider>::parentHierarchyChanged();
        // JUCE 9 does not call lookAndFeelChanged when a parent supplies a new
        // inherited look. Replace the pre-parenting stock label with our
        // ParameterValueLabel, which forwards drags and opens double-click typing.
        if (valueLook != &getLookAndFeel()) lookAndFeelChanged();
    }
    void mouseDown(const juce::MouseEvent& event) override
    {
        if (!isEnabled()) return;
        if (event.mods.isPopupMenu()) { if (onContextMenu) onContextMenu(); return; }
        fineDrag.begin(pointerAxis(event), valueToProportionOfLength(getValue()));
        gesture = std::make_unique<juce::Slider::ScopedDragNotification>(*this);
    }
    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (gesture) setValue(proportionOfLengthToValue(fineDrag.drag(pointerAxis(event), event.mods.isShiftDown(),
            getSliderStyle() == juce::Slider::RotaryHorizontalVerticalDrag ? pixelsForFullRange : juce::jmax(1, getWidth()))), juce::sendNotificationSync);
    }
    void mouseUp(const juce::MouseEvent&) override { gesture.reset(); }
    double pixelsForFullRange = 250;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override {}
private:
    void leaveTextBoxToHost()
    {
        for (auto* child : getChildren())
            if (dynamic_cast<juce::TextEditor*>(child) == nullptr)
            {
                leaveKeysToHost(*child);
                // LinearBar adds the slider as a label mouse listener. Our
                // label forwards those events itself, so retain just one path.
                if (dynamic_cast<juce::Label*>(child) != nullptr) child->removeMouseListener(this);
            }
    }
    double pointerAxis(const juce::MouseEvent& event) const
    {
        if (getSliderStyle() == juce::Slider::RotaryHorizontalVerticalDrag) return event.position.x - event.position.y;
        return getSliderStyle() == juce::Slider::LinearVertical ? -event.position.y : event.position.x;
    }
    vfd::ui::FineDrag fineDrag;
    std::unique_ptr<juce::Slider::ScopedDragNotification> gesture;
    int dragDepth = 0;
    juce::LookAndFeel* valueLook = nullptr;
};

class Macro final : public juce::Component
{
public:
    Macro(const juce::String& name, const juce::String& tip) : lock("Lock " + name)
    {
        title.setText(name, juce::dontSendNotification);
        title.setFont(font(21, true));
        title.setColour(juce::Label::textColourId, ink);
        title.setJustificationType(juce::Justification::centred);
        title.setMinimumHorizontalScale(1);
        slider.setName(name);
        slider.setTitle(name);
        slider.setTooltip(tip);
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 110, 26);
        slider.setColour(juce::Slider::textBoxTextColourId, midnight);
        slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        slider.getProperties().set("macro", true);
        slider.getProperties().set("captionLock", true);
        vfd::ui::configureSlider(slider);
        slider.pixelsForFullRange = 250;
        slider.setVelocityModeParameters(0.22, 1, 0.0, true, juce::ModifierKeys::shiftModifier);
        lock.setTooltip("Keep " + name.toLowerCase() + " through New Yoi, Mutate and preset changes. Manual edits still work.");
        addAndMakeVisible(slider);
        addAndMakeVisible(title);
        addAndMakeVisible(lock);
    }
    void resized() override
    {
        title.setBounds(0, 111, getWidth(), 26);
        slider.setBounds(0, 0, getWidth(), 160);
        lock.setBounds(ui::macroLockBounds(getWidth()));
    }
    FocusedSlider slider;
    juce::Label title;
    LockButton lock;
};

float readNormalised(juce::AudioProcessorValueTreeState& state, const juce::String& id, float fallback)
{
    if (auto* p = state.getParameter(id)) return p->getValue();
    return fallback;
}

float readActual(juce::AudioProcessorValueTreeState& state, const juce::String& id, float fallback)
{
    if (auto* p = state.getRawParameterValue(id)) return p->load();
    return fallback;
}

class GestureCanvas final : public juce::Component, public juce::TooltipClient
{
public:
    explicit GestureCanvas(juce::AudioProcessorValueTreeState& s) : state(s)
    {
        setTitle("Mouth motion: Start, Body, End");
        setDescription("Three vowel poses across the length of a note. Use the Shape controls to edit numerically.");
        // A mouse target only: space and Return belong to the host (VfdHostKeys.h).
        leaveKeysToHost(*this);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }
    // On PLAY one click opens SHAPE; on SHAPE a click moves the nearest point there and a drag shapes it.
    juce::String getTooltip() override
    {
        return editing ? juce::String("Drag a point up or down to change its vowel. Drag BODY sideways to move it in time. "
                                      "Right-click a point to keep it through New Yoi, Mutate and preset changes.")
                       : juce::String("Click the mouth motion to shape it on the SHAPE page. "
                                      "Right-click a point to keep it through New Yoi, Mutate and preset changes.");
    }
    // A pointing hand where a click opens SHAPE or grabs a point; on SHAPE a crosshair elsewhere, since a
    // click there moves the nearest point to the pointer.
    void setEditing(bool shouldEdit)
    {
        editing = shouldEdit;
        updateCursor(getMouseXYRelative().toFloat());
    }
    void mouseEnter(const juce::MouseEvent& event) override { updateCursor(event.position); }
    void mouseMove(const juce::MouseEvent& event) override { updateCursor(event.position); }
    std::function<void(int)> selectPoint;
    std::function<void()> openShape, beginEdit, endEdit;
    std::function<void(const juce::String&)> contextMenu;
    bool editing = false, snap = true;
    bool latest = false; // engine 4: nine vowels in the "vowel_*" parameters
    int selected = 1;
    float phase = -1;

    // Engine-4 vowels drawn from bright (top) to dark (bottom).
    static constexpr std::array<int, 9> vowelRank { 0, 2, 5, 7, 8, 1, 6, 3, 4 }; // by vowel index: EE EH AH OH OO IH UH AE ER
    static float vowelToVisual(float normalised)
    {
        const int vowel = juce::jlimit(0, 8, juce::roundToInt(normalised * 8.0f));
        return 0.18f + 0.75f * static_cast<float>(vowelRank[static_cast<size_t>(vowel)]) / 8.0f;
    }
    static float visualToVowel(float visual)
    {
        const int rank = juce::jlimit(0, 8, juce::roundToInt((visual - 0.18f) / 0.75f * 8.0f));
        for (int vowel = 0; vowel < 9; ++vowel)
            if (vowelRank[static_cast<size_t>(vowel)] == rank) return static_cast<float>(vowel) / 8.0f;
        return 0.0f;
    }
    float visualFor(const juce::String& id, float fallback) const
    {
        const float value = readNormalised(state, id, fallback);
        return latest ? vowelToVisual(value) : poseToVisual(value);
    }

    static float poseToVisual(float pose)
    {
        return pose <= 0.75f ? 0.18f + pose * 0.6f : 0.63f + (pose - 0.75f) * 1.2f;
    }

    static float visualToPose(float visual)
    {
        return visual <= 0.63f ? (visual - 0.18f) / 0.6f : 0.75f + (visual - 0.63f) / 1.2f;
    }

    juce::Rectangle<float> graph() const { return getLocalBounds().toFloat().reduced(8, 3).withTrimmedLeft(68).withTrimmedRight(64).withTrimmedBottom(19); }
    std::array<juce::Point<float>, 3> points() const
    {
        auto r = graph();
        const float t = juce::jlimit(0.2f, 0.8f, readActual(state, "body_time", 0.5f));
        return {{{ r.getX(), r.getY() + visualFor(pointId(0), 0) * r.getHeight() },
                 { r.getX() + t * r.getWidth(), r.getY() + visualFor(pointId(1), 0.75f) * r.getHeight() },
                 { r.getRight(), r.getY() + visualFor(pointId(2), 0) * r.getHeight() }}};
    }
    void paint(juce::Graphics& g) override
    {
        auto r = graph();
        const juce::Rectangle<float> grid(34, r.getY(), getWidth() - 48.0f, r.getHeight());
        for (int i = 0; i <= 22; ++i)
        {
            auto x = grid.getX() + grid.getWidth() * i / 22.0f;
            g.setColour(cyan.withAlpha(i % 4 == 0 ? 0.17f : 0.065f));
            g.drawVerticalLine(juce::roundToInt(x), r.getY(), r.getBottom());
        }
        for (int i = 0; i <= 6; ++i)
        {
            const auto y = r.getY() + r.getHeight() * i / 6.0f;
            g.setColour(cyan.withAlpha(i % 2 == 0 ? 0.17f : 0.07f));
            g.drawHorizontalLine(juce::roundToInt(y), grid.getX(), grid.getRight());
        }
        const std::array<juce::String, 3> vowelLabels { "EE", latest ? "AH" : "OH", "OO" };
        const std::array<float, 3> vowelPositions { 0.18f, latest ? 0.18f + 0.75f * 5.0f / 8.0f : 0.63f, 0.93f };
        for (int i = 0; i < 3; ++i)
            text(g, vowelLabels[static_cast<size_t>(i)],
                 { 0, juce::roundToInt(r.getY() + vowelPositions[static_cast<size_t>(i)] * r.getHeight()) - 9, 31, 18 },
                 17, cyan, true);
        auto pts = points();
        const auto mouth = editing ? 1.0f : readNormalised(state, "mouth", 0.65f);
        for (int i = 1; i < 3; ++i) pts[static_cast<size_t>(i)].y = pts[0].y + (pts[static_cast<size_t>(i)].y - pts[0].y) * mouth;
        juce::Path path;
        path.startNewSubPath(pts[0]);
        const auto curve = readNormalised(state, "curve", 0.5f);
        const auto exponent = std::exp2((0.5f - curve) * 2.4f);
        const auto looping = ! editing && readActual(state, "loop", 0) >= 0.5f;
        for (std::size_t segment = 0; segment < 2; ++segment)
        {
            for (int i = 1; i <= 64; ++i)
            {
                const auto t = i / 64.0f;
                const auto shaped = std::pow(t, exponent);
                const auto eased = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::pi * shaped);
                const auto x = pts[segment].x + (pts[segment + 1].x - pts[segment].x) * t;
                auto y = pts[segment].y + (pts[segment + 1].y - pts[segment].y) * eased;
                const auto position = (x - r.getX()) / r.getWidth();
                if (looping && position > 0.94f) y += (pts[0].y - y) * ((position - 0.94f) / 0.06f);
                path.lineTo(x, y);
            }
        }
        auto fill = path;
        fill.lineTo(pts[2].x, r.getBottom());
        fill.lineTo(pts[0].x, r.getBottom());
        fill.closeSubPath();
        g.setGradientFill(juce::ColourGradient(cyan.withAlpha(0.46f), r.getTopLeft(), electricBlue.withAlpha(0.03f), r.getBottomLeft(), false));
        g.fillPath(fill);
        g.setColour(cyan.withAlpha(0.12f));
        g.strokePath(path, juce::PathStrokeType(22));
        g.setColour(cyan.withAlpha(0.27f));
        g.strokePath(path, juce::PathStrokeType(10));
        g.setColour(lime.brighter(0.16f));
        g.strokePath(path, juce::PathStrokeType(2.8f));
        if (phase >= 0)
        {
            g.setColour(cream.withAlpha(0.65f));
            const auto x = r.getX() + juce::jlimit(0.0f, 1.0f, phase) * r.getWidth();
            g.drawLine(x, r.getY(), x, r.getBottom(), 1.2f);
        }
        const std::array<juce::String, 3> labels { "START", "BODY", "END" };
        for (int i = 0; i < 3; ++i)
        {
            auto p = pts[static_cast<size_t>(i)];
            if (looping && i == 2) p.y = pts[0].y;
            g.setColour(cyan.withAlpha(0.12f));
            g.fillEllipse(p.x - 23, p.y - 23, 46, 46);
            g.setColour(lime.withAlpha(0.22f));
            g.fillEllipse(p.x - 16, p.y - 16, 32, 32);
            g.setColour(lime);
            g.fillEllipse(p.x - 14, p.y - 14, 28, 28);
            g.setGradientFill(juce::ColourGradient(juce::Colours::white, p.x - 4, p.y - 7,
                                                  lime, p.x + 6, p.y + 9, false));
            g.fillEllipse(p.x - 9, p.y - 9, 18, 18);
            g.setColour(cream);
            g.drawEllipse(p.x - 14, p.y - 14, 28, 28, 1.5f);
            if (editing && selected == i)
            {
                g.setColour(cyan);
                g.drawEllipse(p.x - 18, p.y - 18, 36, 36, 1.4f);
            }
            text(g, labels[static_cast<size_t>(i)], { juce::roundToInt(p.x) - 34, juce::roundToInt(r.getBottom()) + 10, 68, 16 },
                 12, cream.withAlpha(0.75f), true, juce::Justification::centred);
        }
        if (hasKeyboardFocus(true))
        {
            g.setColour(cyan);
            g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1), 5, 1);
        }
    }
    void updateCursor(juce::Point<float> position)
    {
        auto cursor = juce::MouseCursor::PointingHandCursor;
        if (editing)
        {
            float nearest = 100000;
            for (const auto& point : points()) nearest = juce::jmin(nearest, point.getDistanceFrom(position));
            if (nearest > handleRadius) cursor = juce::MouseCursor::CrosshairCursor;
        }
        if (cursor != shownCursor) { shownCursor = cursor; setMouseCursor(cursor); }
    }
    void mouseDown(const juce::MouseEvent& event) override
    {
        const auto pts = points();
        float distance = 100000;
        for (int i = 0; i < 3; ++i)
        {
            const auto d = pts[static_cast<size_t>(i)].getDistanceFrom(event.position);
            if (d < distance) { selected = i; distance = d; }
        }
        if (event.mods.isPopupMenu())
        {
            if (selectPoint) selectPoint(selected);
            if (contextMenu) contextMenu(poseId());
            return;
        }
        if (! editing) { if (openShape) openShape(); return; }
        if (selectPoint) selectPoint(selected);
        if (beginEdit) beginEdit();
        if (auto* p = state.getParameter(poseId())) p->beginChangeGesture();
        if (selected == 1) if (auto* p = state.getParameter("body_time")) p->beginChangeGesture();
        dragging = true;
        mouseDrag(event);
    }
    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (! editing || ! dragging) return;
        const auto r = graph();
        const float visual = (event.position.y - r.getY()) / r.getHeight();
        auto v = latest ? visualToVowel(visual) : juce::jlimit(0.0f, 1.0f, visualToPose(visual));
        if (! latest) v = std::round(v * 4) / 4; // The original engines expose five calibrated vowel poses.
        if (auto* p = state.getParameter(poseId())) p->setValueNotifyingHost(v);
        if (selected == 1)
            if (auto* p = state.getParameter("body_time"))
            {
                auto position = juce::jlimit(0.2f, 0.8f, (event.position.x - r.getX()) / r.getWidth());
                if (snap) position = std::round(position * 20) / 20;
                p->setValueNotifyingHost(p->convertTo0to1(position));
            }
        repaint();
    }
    void mouseUp(const juce::MouseEvent& event) override
    {
        if (! dragging) return;
        if (auto* p = state.getParameter(poseId())) p->endChangeGesture();
        if (selected == 1) if (auto* p = state.getParameter("body_time")) p->endChangeGesture();
        dragging = false;
        if (endEdit) endEdit();
        updateCursor(event.position);
    }
    juce::String pointId(int point) const
    {
        if (latest) return point == 0 ? "vowel_start" : point == 1 ? "vowel_body" : "vowel_end";
        return point == 0 ? "start_pose" : point == 1 ? "body_pose" : "end_pose";
    }
    juce::String poseId() const { return pointId(selected); }
private:
    static constexpr float handleRadius = 23.0f; // the drawn point's outer glow
    juce::AudioProcessorValueTreeState& state;
    juce::MouseCursor::StandardCursorType shownCursor = juce::MouseCursor::PointingHandCursor;
    bool dragging = false;
};
}

namespace
{
constexpr int playPage = 0, shapePage = 1, modPage = 2, libraryPage = 3;

// Library folder column: factory categories and the user's subfolders.
class FolderListModel final : public juce::ListBoxModel
{
public:
    std::vector<juce::String> labels, tooltips;
    int active = -1;
    std::function<void(int)> onSelect;
    int getNumRows() override { return static_cast<int>(labels.size()); }
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool) override
    {
        if (row < 0 || row >= getNumRows()) return;
        const bool on = row == active;
        if (on) { g.setColour(cyan.withAlpha(0.2f)); g.fillRoundedRectangle(1.0f, 1.0f, width - 2.0f, height - 2.0f, 5.0f); }
        g.setColour(on ? cobalt : cyan.withAlpha(0.85f));
        g.fillEllipse(8.0f, height * 0.5f - 2.5f, 5.0f, 5.0f);
        g.setColour(on ? cyan : cream.withAlpha(0.88f));
        g.setFont(font(13, true));
        g.drawText(labels[static_cast<size_t>(row)], juce::Rectangle<int>(20, 0, width - 22, height), juce::Justification::centredLeft, true);
    }
    juce::String getTooltipForRow(int row) override { return row >= 0 && row < static_cast<int>(tooltips.size()) ? tooltips[static_cast<size_t>(row)] : juce::String(); }
    void listBoxItemClicked(int row, const juce::MouseEvent&) override { if (onSelect) onSelect(row); }
};

// A rendered bounce: click loads that variation, drag drops its WAV into the host.
class BounceTile final : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void()> onLoad;
    juce::File file;
    juce::String label;
    int number = 0;
    bool ready = false, pending = false;
    BounceTile() { setTitle("Bounce variation"); setWantsKeyboardFocus(false); }
    void paint(juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced(1.5f);
        const bool over = isMouseOver() && ready;
        g.setColour((ready ? ink : cobalt).withAlpha(ready ? 0.62f : 0.3f));
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour((over ? cyan : cream).withAlpha(ready ? 0.55f : 0.2f));
        g.drawRoundedRectangle(r, 6.0f, over ? 1.6f : 1.0f);
        const auto captionFont = font(ui::bounceCaptionPx, true);
        const auto lines = ui::bounceCaptionLines(pending ? juce::String("RENDERING") : label,
                                                  captionFont, float(getWidth() - ui::bounceFirstLineInset), float(getWidth() - 12));
        const auto layout = ui::bounceCaptionLayout(captionFont, lines, float(getHeight()));
        juce::GlyphArrangement numberGlyphs;
        numberGlyphs.addLineOfText(captionFont, juce::String(number).paddedLeft('0', 2), 6, layout.baselines[0]);
        g.setColour(ready ? lime : cream.withAlpha(0.4f)); numberGlyphs.draw(g);
        if (ready)
        {
            g.setColour(cyan.withAlpha(0.7f));
            for (int i = 0; i < 9; ++i)
            {
                const float h = 2.0f + 6.0f * std::abs(std::sin(static_cast<float>(number * 7 + i) * 0.9f));
                g.fillRect(getWidth() - 34.0f + i * 3.0f, layout.firstCentre - h * 0.5f, 1.6f, h);
            }
        }
        g.setColour(cream.withAlpha(ready ? 0.9f : 0.45f));
        // Centre the visible lettering, rather than two font line-height boxes.
        juce::GlyphArrangement nameGlyphs;
        nameGlyphs.addLineOfText(captionFont, lines[0], 30, layout.baselines[0]);
        nameGlyphs.addLineOfText(captionFont, lines[1], 6, layout.baselines[1]);
        nameGlyphs.draw(g);
    }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    void mouseDown(const juce::MouseEvent&) override { dragged = false; }
    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (dragged || ! ready || ! file.existsAsFile() || event.getDistanceFromDragStart() < 6) return;
        dragged = true;
        juce::DragAndDropContainer::performExternalDragDropOfFiles({ file.getFullPathName() }, false, this);
    }
    void mouseUp(const juce::MouseEvent& event) override
    {
        if (! dragged && ready && event.mouseWasClicked() && onLoad) onLoad();
    }
private:
    bool dragged = false;
};
}

class YoiBoiEditor::Impl final : public juce::Component, private juce::Timer, private juce::ListBoxModel
{
public:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    Impl(juce::AudioProcessorValueTreeState& s, EditorCallbacks cb) : state(s), callbacks(std::move(cb)), shellArtwork(juce::ImageCache::getFromMemory(BinaryData::HandheldShellfullbleed_png, BinaryData::HandheldShellfullbleed_pngSize)), gesture(s), tooltip(*theme)
    {
        setLookAndFeel(theme.get());
        const std::array<juce::String, 4> tabNames { "PLAY", "SHAPE", "MOD", "LIBRARY" };
        for (int i = 0; i < 4; ++i)
        {
            auto& tab = tabs[static_cast<size_t>(i)];
            setupButton(tab, tabNames[static_cast<size_t>(i)], true);
            tab.getProperties().set("italic", true);
            tab.getProperties().set("role", "tab");
            tab.getProperties().set("fontSize", 18.0f);
            tab.onClick = [this, i] { showPage(i); };
        }
        tabs[static_cast<size_t>(modPage)].setTooltip("Talk motion, pitch, tone and articulation (latest sound engine).");
        setupButton(zoom, "SIZE 100%", true);
        zoom.setTitle("Interface zoom and settings");
        zoom.getProperties().set("role", "utility");
        zoom.getProperties().set("fontSize", 12.0f);
        zoom.setTooltip("Choose the device size.");
        zoom.onClick = [this] { showZoomMenu(); };
        setupButton(close, "CLOSE", true);
        close.setTitle("Close plug-in window");
        close.getProperties().set("role", "utility");
        close.setTooltip("Close this device window. Your sound continues playing.");
        close.onClick = [this] { if (callbacks.requestClose) callbacks.requestClose(); };
        setupButton(newYoi, "NEW YOI");
        newYoi.getProperties().set("fontSize", 34.0f);
        newYoi.getProperties().set("italic", true);
        newYoi.getProperties().set("role", "primary");
        newYoi.setTooltip(vfd::ui::words::generate);
        newYoi.onClick = [this] { if (allLocked) { toast(vfd::ui::allLockedMessage); return; }
            if (callbacks.newYoi) callbacks.newYoi();
            toast(callbacks.statusText ? callbacks.statusText() : juce::String("New sound ready")); refreshLibrary(); updateValues(); };
        setupButton(mutate, "MUTATE");
        mutate.getProperties().set("fontSize", 27.0f);
        mutate.getProperties().set("italic", true);
        mutate.getProperties().set("role", "mutate");
        mutate.setTooltip("Make a smaller variation of this sound, keeping every locked group.");
        mutate.onClick = [this] { if (callbacks.mutate) callbacks.mutate(); toast("Variation applied"); refreshLibrary(); };
        setupButton(undo, "UNDO"); setupButton(redo, "REDO");
        undo.getProperties().set("role", "history");
        redo.getProperties().set("role", "history");
        undo.onClick = [this] { if (callbacks.undo) callbacks.undo(); toast("Undone"); refreshLibrary(); };
        redo.onClick = [this] { if (callbacks.redo) callbacks.redo(); toast("Redone"); refreshLibrary(); };
        setupButton(favorite, "FAVORITE", true);
        favorite.getProperties().set("fontSize", 11.0f);
        favorite.getProperties().set("role", "favorite");
        favorite.setTooltip("Favorite a factory or saved preset. Save a new sound first to keep it.");
        favorite.onClick = [this] { if (callbacks.toggleFavorite) callbacks.toggleFavorite(); refreshLibrary(); };
        setupButton(randomPreset, "RANDOM", true);
        randomPreset.setTitle("Random preset");
        randomPreset.getProperties().set("role", "randomPreset");
        randomPreset.setTooltip(vfd::ui::words::shuffle);
        randomPreset.onClick = [this] { loadRandomPreset(); };

        for (auto* b : {&presetName, &presetMenu, &presetPrevious, &presetNext, &presetSave})
        {
            setupButton(*b, b == &presetMenu ? juce::String::fromUTF8("⌄") : b == &presetPrevious ? juce::String::fromUTF8("‹")
                         : b == &presetNext ? juce::String::fromUTF8("›") : b == &presetSave ? "SAVE" : "", true);
            b->getProperties().set("role", b == &presetName ? "presetName" : "chip");
            b->getProperties().set("fontSize", b == &presetName ? ui::heroNamePx : b == &presetSave ? 11.0f : 18.0f);
        }
        presetName.setTitle("Preset name"); presetMenu.setTitle("Preset menu");
        presetPrevious.setTitle("Previous preset"); presetNext.setTitle("Next preset"); presetSave.setTitle("Save preset");
        presetPrevious.onClick = [this] { stepPreset(-1); }; presetNext.onClick = [this] { stepPreset(1); };
        presetSave.onClick = [this] { showSaveDialog(); };
        for (auto* b : {&presetName, &presetMenu})
        {
            vfd::ui::openMenuOnPress(*b);
            b->onClick = [safe = juce::Component::SafePointer<Impl>(this)] {
                juce::MessageManager::callAsync([safe] { if (safe) safe->showPresetMenu(); });
            };
        }
        presetPrevious.setTooltip("Load the previous saved preset, keeping locks.");
        presetNext.setTooltip("Load the next saved preset, keeping locks.");

        family.addItemList({ "ALL FAMILIES", "RUBBER", "METAL", "THROAT", "SQUEAK" }, 1);
        family.setSelectedId(1, juce::dontSendNotification);
        family.setTitle("Generation family");
        family.setTooltip("New Yoi stays in the selected family. All Families permits a new family.");
        leaveKeysToHost(family);
        family.onChange = [this] { if (callbacks.setGenerationFamily) callbacks.setGenerationFamily(family.getText()); };
        addAndMakeVisible(family);

        const std::array<juce::String, 6> names { "MOUTH", "SIZE", "BITE", "DIRT", "LENGTH", "SUB" };
        const std::array<juce::String, 6> descriptions {
            "How far the sound moves through the vowel shape. Zero holds its starting vowel.",
            "Make the mouth larger and deeper without changing the played note.",
            "Add harmonics and a sharper FM articulation.",
            "Add saturation with calibrated level compensation.",
            "Set one vowel gesture's duration, in beats with Sync or milliseconds without it.",
            "Blend in a clean sine sub, separate from the mouth distortion." };
        const std::array<juce::String, 6> ids { "mouth", "size", "bite", "dirt", "length_division", "sub" };
        for (int i = 0; i < 6; ++i)
        {
            auto& m = macros[static_cast<size_t>(i)];
            m = std::make_unique<Macro>(names[static_cast<size_t>(i)], descriptions[static_cast<size_t>(i)]);
            addAndMakeVisible(*m);
            m->slider.onDragStart = [this, name = names[static_cast<size_t>(i)]] { beginEdit("Adjust " + name); };
            m->slider.onDragEnd = [this] { endEdit(); };
            m->lock.setToggleState(i >= 4, juce::dontSendNotification);
            m->lock.onClick = [this, i] {
                if (callbacks.setLock) callbacks.setLock(i, macros[static_cast<size_t>(i)]->lock.getToggleState());
                else fallbackLocks[static_cast<size_t>(i)] = macros[static_cast<size_t>(i)]->lock.getToggleState();
            };
            if (i != 4) attachMacro(i, ids[static_cast<size_t>(i)]);
        }

        setupButton(oneShot, "ONE SHOT", true); setupButton(loop, "LOOP", true);
        oneShot.onClick = [this] { setParam("loop", 0); };
        loop.onClick = [this] { setParam("loop", 1); };
        bindContext(oneShot, "loop"); bindContext(loop, "loop");
        setupButton(sync, "SYNC", true);
        sync.getProperties().set("role", "sync");
        sync.setClickingTogglesState(true);
        sync.setTooltip("Use musical divisions for Length. Switching keeps both free and synced values.");
        // Use the same transaction path as the other buttons so switching
        // timing mode is included in the instrument's sound Undo history.
        sync.onClick = [this] { setParam("sync", sync.getToggleState() ? 1.0f : 0.0f); };
        sync.setEnabled(state.getParameter("sync") != nullptr);
        bindContext(sync, "sync");
        subMode.addItemList({ "OFF", "DIRECT", "DRIVEN" }, 1);
        subMode.setTitle("Sub routing");
        leaveKeysToHost(subMode);
        subMode.setTooltip("Off mutes the sine sub. Direct adds it after the body distortion. Driven saturates the sub.");
        subMode.onChange = [this] { if (! updatingInspector) setParam("sub_mode", (subMode.getSelectedId() - 1) / 2.0f); };
        subMode.getProperties().set("captionLock", true);
        subMode.getProperties().set("compactText", true);
        addAndMakeVisible(subMode); bindContext(subMode, "sub_mode");
        setupButton(lowCut, "BODY LOW-CUT", true);
        lowCut.getProperties().set("role", "filter");
        lowCut.getProperties().set("fontSize", 12.0f);
        // Keep the BEFORE caption centred in its original well; the lock fits in the right padding.
        lowCut.getProperties().set("lockInPadding", true);
        lowCut.setTooltip("Remove sub frequencies from the talking body so the direct sine stays clean.");
        lowCut.onClick = [this] { setParam("low_cut", readActual(state, "low_cut", 1) < 0.5f ? 1.0f : 0.0f); };
        bindContext(lowCut, "low_cut");
        lengthFeel.addItemList(juce::StringArray { "STRAIGHT", juce::String("TRIPLET"), juce::String("DOTTED") }, 1);
        lengthFeel.setTitle("Length rhythm");
        leaveKeysToHost(lengthFeel);
        lengthFeel.setTooltip("Apply straight, triplet or dotted timing to the Length division. Available when Sync is on.");
        lengthFeel.onChange = [this] { if (! updatingInspector) setParam("length_feel", (lengthFeel.getSelectedId() - 1) / 2.0f); };
        lengthFeel.getProperties().set("captionLock", true);
        lengthFeel.getProperties().set("compactText", true);
        addAndMakeVisible(lengthFeel); bindContext(lengthFeel, "length_feel");
        setupButton(preview, "PREVIEW", true);
        preview.getProperties().set("role", "preview");
        preview.getProperties().set("italic", true);
        preview.setTooltip("Audition a short bass note. External MIDI takes priority.");
        preview.onClick = [this] { if (callbacks.togglePreview) callbacks.togglePreview(); };
        prepareSmallSlider(glide, "Glide", "glide_ms", " ms", glideAttachment);
        prepareSmallSlider(output, "Output", "output_db", " dB", outputAttachment);
        for (auto* numeric : { &glide, &output })
        {
            numeric->getProperties().set("valueOnly", true);
            numeric->setSliderStyle(juce::Slider::LinearBar);
            numeric->setTextBoxStyle(juce::Slider::TextBoxLeft, false, 70, 31);
            numeric->setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
            numeric->setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            numeric->setTooltip(numeric->getName() + ": drag to adjust, or click the value to type.");
        }

        gesture.openShape = [this] { showPage(1); };
        gesture.selectPoint = [this](int p) { selectedPoint.setSelectedId(p + 1, juce::dontSendNotification); syncShapeInspector(); repaint(103, 310, 667, 50); };
        gesture.beginEdit = [this] { beginEdit("Edit mouth motion"); };
        gesture.endEdit = [this] { endEdit(); };
        gesture.contextMenu = [this](const juce::String& id) { showParameterMenu(id, gesture); };
        addAndMakeVisible(gesture);
        selectedPoint.addItemList({ "START", "BODY", "END" }, 1);
        selectedPoint.setSelectedId(2, juce::dontSendNotification);
        selectedPoint.setTitle("Selected gesture point");
        leaveKeysToHost(selectedPoint);
        selectedPoint.onChange = [this] { gesture.selected = selectedPoint.getSelectedId() - 1; syncShapeInspector(); gesture.repaint(); repaint(103, 310, 667, 50); };
        pose.addItemList(vowels, 1); pose.setSelectedId(4, juce::dontSendNotification); pose.setTitle("Vowel pose");
        leaveKeysToHost(pose);
        pose.onChange = [this] { if (! updatingInspector) setParam(poseId(), static_cast<float>(pose.getSelectedId() - 1) / (latestEngine ? 8.0f : 4.0f)); };
        pose.getProperties().set("captionLock", true);
        pose.onContextMenu = [this] { showParameterMenu(poseId(), pose); };
        setupButton(snap, "TIME SNAP", true);
        snap.setClickingTogglesState(true); snap.setToggleState(true, juce::dontSendNotification);
        snap.onClick = [this] { gesture.snap = snap.getToggleState(); };
        snap.setTooltip("Snap dragged Body timing to 5% steps. Vowels always use five curated poses.");
        setupButton(resetShape, "RESET SHAPE", true);
        resetShape.getProperties().set("fontSize", 17.0f);
        resetShape.getProperties().set("role", "chip");
        resetShape.setTooltip("Restore this family's mouth motion. This action can be undone.");
        resetShape.onClick = [this] {
            if (callbacks.resetShape) callbacks.resetShape();
            else { beginEdit("Reset shape"); setParam("start_pose", 0, false); setParam("body_pose", 0.75f, false); setParam("end_pose", 0, false); setParam("body_time", 0.5f, false); setParam("curve", 0.5f, false); endEdit(); }
        };
        setupButton(motionLock, "LOCK", true);
        motionLock.getProperties().set("fontSize", 14.0f);
        motionLock.getProperties().set("role", "filter");
        motionLock.setClickingTogglesState(true);
        motionLock.setTooltip("Lock or unlock Mouth and Length together: they keep their values through New Yoi, Mutate and preset changes.");
        motionLock.onClick = [this] {
            const bool next = motionLock.getToggleState();
            if (callbacks.setLock) { callbacks.setLock(0, next); callbacks.setLock(4, next); }
            else { fallbackLocks[0] = next; fallbackLocks[4] = next; }
        };
        prepareSmallSlider(bodyTime, "Body timing", "body_time", "", bodyAttachment);
        bodyTime.textFromValueFunction = [](double v) { return juce::String(juce::roundToInt(v * 100)) + "%"; };
        bodyTime.valueFromTextFunction = [](const juce::String& t) { return t.getDoubleValue() / 100.0; };
        bodyTime.updateText();
        prepareSmallSlider(curve, "Curve", "curve", "", curveAttachment);
        curve.textFromValueFunction = [](double v) { return juce::String(juce::roundToInt(v * 100)) + "%"; };
        curve.valueFromTextFunction = [](const juce::String& t) { return t.getDoubleValue() / 100.0; };
        curve.updateText();
        addAndMakeVisible(selectedPoint); addAndMakeVisible(pose);

        // ---- MOD page (engine 4). Every control is a real, automatable parameter.
        setupModCombo(talkModeBox, "Talk mode", "talk_mode", { "PER NOTE", "SYNCED TALK", "MOD WHEEL", "AFTERTOUCH" },
            "Per Note: one vowel sweep per note. Synced Talk: the mouth moves on the beat, locked to the song position. Mod Wheel / Aftertouch: scrub the vowel motion live.");
        setupModCombo(talkRateBox, "Talk rate", "talk_rate", { "1/16", "1/8", "1/4", "1/2", "1 BAR" },
            "How long one synced talk cycle lasts.");
        setupModCombo(talkFeelBox, "Talk feel", "talk_feel", { "STRAIGHT", "TRIPLET", "DOTTED" },
            "Straight, triplet (2/3) or dotted (3/2) talk timing.");
        setupModToggle(meterBarsToggle, "BAR = METER", "meter_bars",
            "Off: 1 Bar is four beats. On: 1 Bar follows the host's time signature (for example three beats in 3/4).");
        setupModSlider(bendSlider, "Bend range", "bend_range", [](double v) { return "+/-" + juce::String(juce::roundToInt(v)) + " ST"; },
            "Pitch-wheel range in semitones, up to two octaves for dive bombs.");
        setupModCombo(glideModeBox, "Glide mode", "glide_mode", { "ALWAYS", "LEGATO" },
            "Always: glide whenever the previous note still sounds. Legato: glide only between connected notes.");
        setupModSlider(dropSlider, "Pitch drop", "pitch_env", [](double v) { const auto r = std::round(v * 10.0) / 10.0; return (r > 0 ? "+" : "") + juce::String(r, 1) + " ST"; },
            "Each note starts this far from its pitch and settles onto it. Positive values drop, negative values rise.", true);
        setupModSlider(dropTimeSlider, "Pitch drop time", "pitch_env_ms", [](double v) { return juce::String(juce::roundToInt(v)) + " MS"; },
            "How long the pitch takes to settle.");
        setupModCombo(shaperBox, "Shaper", "shaper", { "CLASSIC", "DIODE", "FOLD", "CRUSH" },
            "Character of the Dirt stage, inside the 4x oversampled path. Classic is the original tanh.");
        setupModSlider(squashSlider, "Squash", "squash", [](double v) { return juce::String(juce::roundToInt(v * 100)) + "%"; },
            "Three-band upward and downward compression of the talking body, in the spirit of OTT.", false, 0.01);
        setupModSlider(widthSlider, "Body width", "width", [](double v) { return juce::String(juce::roundToInt(v * 100)) + "%"; },
            "Stereo width for the talking body above 180 Hz. The sub always stays mono.", false, 0.01);
        setupModToggle(subResetToggle, "SUB RESET", "sub_reset",
            "Restart the sub's waveform on every new note for an identical punch each time.");
        setupModCombo(onsetBox, "Onset glide", "onset_glide", { "NONE", "W", "Y" },
            "Slide into the first vowel from a W (\"wah\") or Y (\"yoi\") mouth.");
        setupModCombo(consonantBox, "Consonant", "consonant", { "NONE", "T", "K", "CH" },
            "A short consonant burst at the start of each note.");
        setupModSlider(consonantLevelSlider, "Consonant level", "consonant_level", [](double v) { return juce::String(juce::roundToInt(v * 100)) + "%"; },
            "Loudness of the consonant burst.", false, 0.01);
        setupModSlider(releaseSlider, "Release", "release_ms", [](double v) { return juce::String(juce::roundToInt(v)) + " MS"; },
            "How long a note rings after you let go. Lower is tighter; 75 ms is the original.");
        // Velocity amounts and the amp attack stay parameters (host automation, presets) but have no
        // MOD controls: the macro knobs already cover how the sound feels.

        // ---- A/B compare (PLAY page)
        for (auto* b : { &abA, &abB, &abCopy })
        {
            setupButton(*b, b == &abA ? "A" : b == &abB ? "B" : "COPY", true);
            b->getProperties().set("role", "chip");
            b->getProperties().set("fontSize", 11.0f);
        }
        abA.setTitle("Compare slot A"); abB.setTitle("Compare slot B"); abCopy.setTitle("Copy compare slot");
        abA.setTooltip("Compare: switch to slot A. Edits stay in the slot you are on.");
        abB.setTooltip("Compare: switch to slot B. The first visit copies the current sound.");
        abCopy.setTooltip("Copy the slot you are on into the other slot.");
        abA.onClick = [this] { if (callbacks.selectAbSlot) callbacks.selectAbSlot(0); toast("Slot A"); };
        abB.onClick = [this] { if (callbacks.selectAbSlot) callbacks.selectAbSlot(1); toast("Slot B"); };
        abCopy.onClick = [this] { if (callbacks.copyAbSlot) callbacks.copyAbSlot(); toast(abActive == 0 ? "Copied A to B" : "Copied B to A"); };

        const std::array<juce::String, 3> filters { "ALL SOUNDS", "FAVORITES", "SAVED" };
        for (int i = 0; i < 3; ++i)
        {
            auto& button = libraryFilters[static_cast<size_t>(i)];
            setupButton(button, filters[static_cast<size_t>(i)], true);
            button.getProperties().set("fontSize", 14.0f);
            button.getProperties().set("role", "filter");
            button.onClick = [this, i] { activeFilter = i; showingBounces = false; refreshLibrary(); };
        }
        folderList.setModel(&folderModel);
        folderList.setRowHeight(23);
        folderList.setOutlineThickness(0);
        folderList.setTitle("Preset folders");
        folderList.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        folderModel.onSelect = [this](int row) { activeFilter = 3 + row; showingBounces = false; refreshLibrary(); };
        addChildComponent(folderList);

        // ---- Bounce variations (LIBRARY page)
        for (auto* b : { &viewSounds, &viewBounces })
        {
            setupButton(*b, b == &viewSounds ? "SOUNDS" : "BOUNCES", true);
            b->getProperties().set("role", "chip");
            b->getProperties().set("fontSize", 11.0f);
        }
        viewSounds.onClick = [this] { showingBounces = false; refreshLibrary(); };
        viewBounces.onClick = [this] { showingBounces = true; refreshLibrary(); };
        viewBounces.setTooltip("Rendered variations: click a tile to load it, drag it into your DAW.");
        for (auto* b : { &bounce8, &bounce16, &bounceNew, &bounceMutate, &bounceFolderButton })
        {
            setupButton(*b, b == &bounce8 ? "8" : b == &bounce16 ? "16" : b == &bounceNew ? "NEW YOI" : b == &bounceMutate ? "MUTATE" : "FOLDER", true);
            b->getProperties().set("role", b == &bounceFolderButton ? "filter" : "chip");
            b->getProperties().set("fontSize", 11.0f);
        }
        bounce8.setTitle("Bounce 8 variations"); bounce16.setTitle("Bounce 16 variations");
        bounceNew.setTitle("Bounce New Yoi variations"); bounceMutate.setTitle("Bounce Mutate variations");
        bounceFolderButton.setTitle("Choose bounce folder");
        bounce8.onClick = [this] { bounceCount = 8; updateValues(); };
        bounce16.onClick = [this] { bounceCount = 16; updateValues(); };
        bounceNew.onClick = [this] { bounceUsesMutate = false; updateValues(); };
        bounceMutate.onClick = [this] { bounceUsesMutate = true; updateValues(); };
        bounceFolderButton.setTooltip("Choose where bounces are written. Default: Music > YOI-BOI Bounces > today's date.");
        bounceFolderButton.onClick = [this] { chooseBounceFolder(); };
        setupButton(bounceGo, "BOUNCE", true);
        bounceGo.setTitle("Bounce variations");
        bounceGo.setTooltip("Render New Yoi or Mutate variations of a one-bar phrase at the host tempo to WAV files. Locks and exclusions apply.");
        bounceGo.onClick = [this] { startBounce(); };
        bounceViewport.setViewedComponent(&bounceTileContent, false);
        bounceViewport.setScrollBarsShown(true, false);
        bounceViewport.setScrollBarThickness(8);
        bounceViewport.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::never);
        bounceViewport.setTitle("Bounce variations; scroll for more");
        leaveKeysToHost(bounceViewport);
        addChildComponent(bounceViewport);
        for (int i = 0; i < static_cast<int>(tiles.size()); ++i)
        {
            auto& tile = tiles[static_cast<size_t>(i)];
            tile.number = i + 1;
            tile.setTooltip("Click to load this variation (Undo returns). Drag the tile into your DAW to use the WAV.");
            tile.onLoad = [this, i] { if (callbacks.loadBounceVariant) { callbacks.loadBounceVariant(i); toast("Variation " + juce::String(i + 1) + " loaded"); } };
            bounceTileContent.addChildComponent(tile);
        }
        search.setTextToShowWhenEmpty("Search sounds", vfd::ui::screenText(cream, ink));
        search.setTitle("Search sounds");
        search.setFont(font(14));
        search.onTextChange = [this] { refreshLibrary(); };
        // Return (or Escape) ends typing: the space bar goes back to the host and the arrows to presets.
        search.onReturnKey = [this] { releaseSearch(); };
        search.onEscapeKey = [this] { releaseSearch(); };
        addAndMakeVisible(search);
        library.setModel(this);
        library.setRowHeight(ui::libraryRowHeight);
        library.setOutlineThickness(0);
        library.setTitle("Presets. Select a row, then double-click it or press LOAD.");
        library.setMultipleSelectionEnabled(false);
        addAndMakeVisible(library);
        setupButton(load, "LOAD", true);
        load.onClick = [this] { loadSelected(); };
        setupButton(save, "SAVE PRESET", true);
        save.onClick = [this] { showSaveDialog(); };

        auto infoTypeface = juce::Typeface::createSystemTypefaceFor(
            BinaryData::ChakraPetchSemiBold_ttf, BinaryData::ChakraPetchSemiBold_ttfSize);
        const auto infoTheme = vfd::themeFor("YOI-BOI");
        infoButton = std::make_unique<vfd::InfoButton>(infoTheme, infoTypeface);
        infoButton->paintKey = [infoTheme, infoTypeface](juce::Graphics& g, juce::Rectangle<float> bounds,
                                                       bool over, bool down)
        {
            // Restore the original resin key; shared INFO owns the update light and behaviour.
            juce::Graphics::ScopedSaveState saved(g);
            const auto scale = juce::jmin(bounds.getWidth() / 96.0f, bounds.getHeight() / 38.0f);
            g.addTransform(juce::AffineTransform::scale(scale).translated(
                bounds.getX() + (bounds.getWidth() - 96.0f * scale) * 0.5f,
                bounds.getY() + (bounds.getHeight() - 38.0f * scale) * 0.5f));
            const juce::Rectangle<float> socket(1, 1, 94, 36);
            g.setColour(juce::Colours::black.withAlpha(0.44f));
            g.fillRoundedRectangle(socket.translated(0, 1), 11);
            g.setGradientFill(juce::ColourGradient(infoTheme.socket.darker(0.5f), 0, 1,
                                                  infoTheme.socket.brighter(0.32f), 0, 37, false));
            g.fillRoundedRectangle(socket, 10);
            g.setColour(infoTheme.accent.withAlpha(0.25f));
            g.drawRoundedRectangle(socket.reduced(0.5f), 10, 0.8f);
            g.setColour(juce::Colours::black.withAlpha(0.73f));
            g.fillRoundedRectangle({ 5, 4, 86, 29 }, 8);
            const auto cap = juce::Rectangle<float>(7, down ? 7.0f : 5.0f, 82, 26);
            if (!down) {
                g.setColour(infoTheme.keyBottom.darker(0.7f));
                g.fillRoundedRectangle(cap.translated(0, 3), 7);
            }
            const auto top = over ? infoTheme.keyTop.brighter(0.12f) : infoTheme.keyTop;
            g.setGradientFill(juce::ColourGradient(top, 0, cap.getY(), infoTheme.keyBottom,
                                                  0, cap.getBottom(), false));
            g.fillRoundedRectangle(cap, 7);
            g.setColour(juce::Colours::white.withAlpha(down ? 0.30f : 0.75f));
            g.drawRoundedRectangle(cap.reduced(0.65f), 6.2f, 0.8f);
            g.setColour(infoTheme.accent.withAlpha(0.24f));
            g.drawHorizontalLine(static_cast<int>(cap.getBottom() - 2), 15, 81);
            g.setFont(vfd::font(infoTypeface, 12.5f).withExtraKerningFactor(0.16f));
            g.setColour(infoTheme.keyInk);
            g.drawText("INFO", cap.translated(0, -0.3f), juce::Justification::centred, false);
        };
        infoOverlay = std::make_unique<vfd::InfoOverlay>("YOI-BOI", infoTheme,
            BinaryData::VfdLogo_svg, static_cast<size_t>(BinaryData::VfdLogo_svgSize), infoTypeface);
        infoButton->onClick = [this] { infoOverlay->open(infoButton.get()); };
        addAndMakeVisible(*infoButton);
        // Parent INFO to the untransformed editor in the outer constructor.
        refreshLibrary();
        updateValues();
        setSize(designWidth, designHeight);
        showPage(0);
        startTimer(33);
        addMouseListener(this, true);
    }

    ~Impl() override
    {
        stopTimer();
        removeMouseListener(this);
        if (saveWindow) { saveWindow->setVisible(false); saveWindow->exitModalState(0); }
        library.setModel(nullptr);
        folderList.setModel(nullptr);
        bounceViewport.setViewedComponent(nullptr, false);
        modAttachments.clear();
        for (auto& attachment : macroAttachments) attachment.reset();
        glideAttachment.reset(); outputAttachment.reset(); bodyAttachment.reset(); curveAttachment.reset();
        setLookAndFeel(nullptr);
    }

    void setupButton(juce::TextButton& button, const juce::String& name, bool dark = false)
    {
        button.setButtonText(name); button.setTitle(name);
        button.getProperties().set("fontSize", 18.0f);
        leaveKeysToHost(button);
        button.getProperties().set("dark", dark); addAndMakeVisible(button);
    }
    void setupModCombo(ParameterCombo& box, const juce::String& title, const juce::String& id,
                       const juce::StringArray& items, const juce::String& tip)
    {
        box.addItemList(items, 1);
        box.getProperties().set("compactText", true);
        box.setTitle(title);
        box.setTooltip(tip);
        leaveKeysToHost(box);
        const int count = items.size();
        box.onChange = [this, &box, id, count] {
            if (! updatingInspector) setParam(id, count > 1 ? static_cast<float>(box.getSelectedId() - 1) / static_cast<float>(count - 1) : 0.0f);
        };
        bindContext(box, id);
        addChildComponent(box);
        modCombos.push_back({ &box, id, count });
        modControls.push_back(&box);
    }
    void setupModSlider(FocusedSlider& slider, const juce::String& title, const juce::String& id,
                        std::function<juce::String(double)> display, const juce::String& tip, bool bipolar = false,
                        double textScale = 1.0)
    {
        slider.setTitle(title); slider.setName(title);
        slider.setSliderStyle(juce::Slider::LinearBar);
        slider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 120, 22);
        slider.getProperties().set("modBar", true);
        if (bipolar) slider.getProperties().set("bipolar", true);
        slider.setColour(juce::Slider::textBoxTextColourId, cream);
        slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        slider.setScrollWheelEnabled(false);
        slider.setTooltip(tip);
        slider.onDragStart = [this, title] { beginEdit("Adjust " + title); };
        slider.onDragEnd = [this] { endEdit(); };
        bindContext(slider, id);
        addChildComponent(slider);
        if (state.getParameter(id) != nullptr)
        {
            modAttachments.push_back(std::make_unique<SliderAttachment>(state, id, slider));
            slider.textFromValueFunction = std::move(display);
            // Typed values use the displayed units ("45%", "120 ms", "+12 st").
            slider.valueFromTextFunction = [textScale](const juce::String& t) {
                return t.replace("+/-", "").retainCharacters("0123456789.-").getDoubleValue() * textScale;
            };
            slider.updateText();
        }
        else slider.setEnabled(false);
        modControls.push_back(&slider);
    }
    void setupModToggle(ParameterButton& button, const juce::String& title, const juce::String& id, const juce::String& tip)
    {
        setupButton(button, title, true);
        button.getProperties().set("role", "filter");
        button.getProperties().set("fontSize", 12.0f);
        button.setTooltip(tip);
        button.onClick = [this, id] { setParam(id, readActual(state, id, 0) < 0.5f ? 1.0f : 0.0f); };
        bindContext(button, id);
        button.setVisible(false);
        modToggles.push_back({ &button, id });
        modControls.push_back(&button);
    }
    void chooseBounceFolder()
    {
        const auto start = bounceFolder != juce::File {} ? bounceFolder
                         : callbacks.defaultBounceFolder ? callbacks.defaultBounceFolder().getParentDirectory() : juce::File();
        folderChooser = std::make_unique<juce::FileChooser>("Choose a folder for YOI-BOI bounces", start);
        folderChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
            [safe = juce::Component::SafePointer<Impl>(this)](const juce::FileChooser& chooser) {
                if (safe == nullptr) return;
                const auto chosen = chooser.getResult();
                if (chosen != juce::File {}) { safe->bounceFolder = chosen; safe->toast("Bounces go to " + chosen.getFileName()); }
            });
    }
    void startBounce()
    {
        if (! callbacks.startBounce) return;
        if (callbacks.startBounce(bounceCount, bounceUsesMutate, bounceFolder))
        {
            showingBounces = true;
            toast("Bouncing " + juce::String(bounceCount) + " variations");
            refreshLibrary();
        }
        else toast(callbacks.statusText ? callbacks.statusText() : juce::String("Bounce is busy"));
    }

    template <typename Control>
    void bindContext(Control& control, const juce::String& id)
    {
        control.getProperties().set("parameterId", id);
        control.onContextMenu = [this, &control, id] { showParameterMenu(id, control); };
    }
    void showParameterMenu(const juce::String& id, juce::Component& target)
    {
        if (! callbacks.setParameterLock || ! callbacks.isParameterLocked) return;
        const auto* parameter = state.getParameter(id);
        juce::PopupMenu menu;
        menu.setLookAndFeel(theme.get());
        menu.addSectionHeader(parameter != nullptr ? parameter->getName(50) : id);
        const bool excluded = callbacks.isParameterLocked(id);
        menu.addItem(1, "Lock (randomizing and presets leave it alone)", true, excluded);
        if (id == "length_division")
        {
            if (const auto* division = dynamic_cast<const juce::AudioParameterChoice*>(parameter))
            {
                juce::PopupMenu rhythm;
                for (int i = 0; i < division->choices.size(); ++i)
                {
                    juce::PopupMenu feel;
                    feel.addItem(100 + i * 3, division->choices[i] + " straight");
                    feel.addItem(101 + i * 3, division->choices[i] + " triplet");
                    feel.addItem(102 + i * 3, division->choices[i] + " dotted");
                    rhythm.addSubMenu(division->choices[i], feel);
                }
                menu.addSubMenu("Choose musical length", rhythm);
            }
        }
        // A right-click menu opens at the pointer; hanging it from the control put it under the
        // whole gesture pad.
        menu.showMenuAsync(vfd::ui::menuOptions(target),
            [safe = juce::Component::SafePointer<Impl>(this), keepLook = theme, id, excluded](int result) {
                if (safe == nullptr) return;
                if (result == 1)
                {
                    safe->callbacks.setParameterLock(id, ! excluded);
                    safe->toast(excluded ? "Unlocked" : "Locked: randomizing and presets leave it alone");
                    safe->updateValues();
                }
                else if (result >= 100 && id == "length_division")
                {
                    const int division = (result - 100) / 3, feel = (result - 100) % 3;
                    if (const auto* p = safe->state.getParameter(id))
                    {
                        safe->beginEdit("Choose musical length");
                        safe->setParam(id, p->convertTo0to1(static_cast<float>(division)), false);
                        safe->setParam("length_feel", feel / 2.0f, false);
                        safe->endEdit();
                    }
                }
            });
    }
    void showZoomMenu()
    {
        juce::PopupMenu menu;
        menu.setLookAndFeel(theme.get());
        menu.addSectionHeader("DEVICE SIZE");
        auto* editor = findParentComponentOfClass<YoiBoiEditor>();
        const int current = editor != nullptr ? juce::roundToInt(editor->getWidth() * 100.0 / shellWidth) : 100;
        const auto* display = editor != nullptr ? juce::Desktop::getInstance().getDisplays().getDisplayForRect(editor->getScreenBounds())
                                                : juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        const auto area = display != nullptr ? display->userBounds.toNearestInt() : juce::Rectangle<int>(0, 0, 1920, 1080);
        vfd::ui::addSizeMenuItems(menu, {shellWidth, shellHeight}, area, current);
        menu.addSeparator();
        menu.addSectionHeader(juce::String("YOI-BOI ") + versionString);
        const int engine = callbacks.soundEngine ? callbacks.soundEngine() : 4;
        if (engine < 4)
        {
            menu.addItem(10, engine == 1 ? "Original 0.1.0 / 0.1.1 sound preserved"
                           : engine == 2 ? "Original 0.1.2 sound preserved"
                                         : "Original 0.1.3 - 0.1.6 sound preserved", false, true);
            menu.addItem(11, "Use latest sound (changes tone)", static_cast<bool>(callbacks.useLatestSoundEngine));
        }
        else menu.addItem(10, "Latest sound engine", false, true);
        if (callbacks.audioSettings) { menu.addSeparator(); menu.addItem(2, "Audio / MIDI settings"); }
        menu.showMenuAsync(vfd::ui::menuOptions(zoom),
            [safe = juce::Component::SafePointer<Impl>(this), keepLook = theme, area](int result) {
                if (safe == nullptr) return;
                if (result == 1000) result = vfd::ui::largestFittingSize({shellWidth, shellHeight}, area);
                if (result == 2 && safe->callbacks.audioSettings) safe->callbacks.audioSettings();
                else if (result == 11 && safe->callbacks.useLatestSoundEngine)
                {
                    safe->callbacks.useLatestSoundEngine();
                    safe->toast("Latest sound enabled. Undo restores the original.");
                    safe->updateValues();
                }
                else if (result == 90 || result == 100 || result == 125 || result == 150)
                    if (auto* parent = safe->findParentComponentOfClass<YoiBoiEditor>())
                    {
                        parent->setSize(shellWidth * result / 100, shellHeight * result / 100);
                        if (safe->callbacks.setEditorZoom) safe->callbacks.setEditorZoom(result);
                    }
            });
    }
    void beginEdit(const juce::String& name) { idle.userInput(vfd::ui::monotonicMs()); if (callbacks.beginEdit) callbacks.beginEdit(name); }
    void endEdit() { if (callbacks.endEdit) callbacks.endEdit(); updateValues(); }
    void setParam(const juce::String& id, float normalised, bool transaction = true)
    {
        if (auto* parameter = state.getParameter(id))
        {
            if (transaction) beginEdit("Adjust " + parameter->getName(40));
            parameter->beginChangeGesture(); parameter->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, normalised)); parameter->endChangeGesture();
            if (transaction) endEdit();
        }
    }
    void prepareSmallSlider(FocusedSlider& slider, const juce::String& name, const juce::String& id,
                            const juce::String& suffix, std::unique_ptr<SliderAttachment>& attachment)
    {
        slider.setTitle(name); slider.setName(name);
        slider.getProperties().set("captionLock", true);
        slider.getProperties().set("shapeValue", id == "body_time" || id == "curve");
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 68, 28);
        slider.setColour(juce::Slider::textBoxTextColourId, cream);
        slider.setTextValueSuffix(suffix);
        slider.setScrollWheelEnabled(false);
        slider.onDragStart = [this, name] { beginEdit("Adjust " + name); };
        slider.onDragEnd = [this] { endEdit(); };
        bindContext(slider, id);
        addAndMakeVisible(slider);
        if (state.getParameter(id)) attachment = std::make_unique<SliderAttachment>(state, id, slider);
        else slider.setEnabled(false);
    }
    void attachMacro(int index, const juce::String& id)
    {
        auto& slider = macros[static_cast<size_t>(index)]->slider;
        bindContext(slider, id);
        macroAttachments[static_cast<size_t>(index)].reset();
        if (auto* parameter = state.getParameter(id))
        {
            macroAttachments[static_cast<size_t>(index)] = std::make_unique<SliderAttachment>(state, id, slider);
            if (index == 4)
            {
                slider.textFromValueFunction = [this, parameter, id](double v) {
                    if (id == "length_ms") return juce::String(juce::roundToInt(v)) + " ms";
                    const auto feel = juce::roundToInt(readActual(state, "length_feel", 0));
                    return parameter->getText(parameter->convertTo0to1(static_cast<float>(v)), 32)
                        + (feel == 1 ? " T" : feel == 2 ? " D" : "");
                };
                slider.valueFromTextFunction = [parameter, id](const juce::String& t) {
                    const auto value = t.trim().trimCharactersAtEnd(" TtDd.").trim();
                    return id == "length_ms" ? t.getDoubleValue() : static_cast<double>(parameter->convertFrom0to1(parameter->getValueForText(value)));
                };
            }
            else
            {
                slider.textFromValueFunction = [parameter](double v) { return juce::String(juce::roundToInt(parameter->convertTo0to1(static_cast<float>(v)) * 100)) + "%"; };
                slider.valueFromTextFunction = [parameter](const juce::String& t) { return static_cast<double>(parameter->convertFrom0to1(juce::jlimit(0.0f, 1.0f, t.getFloatValue() / 100))); };
            }
            slider.updateText();
        }
        else slider.setEnabled(false);
    }

    void paintShell(juce::Graphics& g)
    {
        // Build the shell (with its inserted INFO band) once per size and screen density, then blit it. Drawing
        // four high-quality slices of a 1536 x 1024 image on every 30 Hz frame dominated the editor's cost.
        const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        const juce::Rectangle<int> area(shellX, shellY, shellWidth, shellHeight);
        const int w = juce::jmax(1, juce::roundToInt(area.getWidth() * scale));
        const int h = juce::jmax(1, juce::roundToInt(area.getHeight() * scale));
        if (shellCache.getWidth() != w || shellCache.getHeight() != h)
        {
            shellCache = juce::Image(juce::Image::ARGB, w, h, true);
            juce::Graphics cache(shellCache);
            // A tight corner matching the artwork: the standalone's transparent window shows the desktop there.
            juce::Path silhouette;
            silhouette.addRoundedRectangle(10.5f, 19.0f, 1057.6f, 719.0f, 10.0f);
            cache.reduceClipRegion(silhouette, juce::AffineTransform::translation(-static_cast<float>(shellX), -static_cast<float>(shellY)).scaled(scale));
            drawShellSlices(cache, scale);
        }
        g.drawImage(shellCache, area.toFloat());
    }
    // Draws into the cache's physical pixels. Every slice lands on whole pixel rows so neighbouring slices share
    // an exact boundary; fractional edges at 125% and 150% left a see-through row at each seam of the band.
    void drawShellSlices(juce::Graphics& g, float scale)
    {
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        const auto px = [&](float x) { return juce::roundToInt((x - static_cast<float>(shellX)) * scale); };
        const auto py = [&](float y) { return juce::roundToInt((y - static_cast<float>(shellY)) * scale); };
        // Retain the original control artwork at its exact coordinates. The new
        // board strip is inserted below the utility panel; the bottom rim moves.
        const auto drawShellSlice = [&](float destinationY, float destinationHeight,
                                       float sourceY, float sourceHeight)
        {
            const auto sourceScale = static_cast<float>(shellArtwork.getHeight()) / artworkHeight;
            const int top = py(destinationY), bottom = py(destinationY + destinationHeight);
            g.drawImage(shellArtwork, px(0), top, px(static_cast<float>(designWidth)) - px(0), bottom - top,
                        0, juce::roundToInt(sourceY * sourceScale),
                        shellArtwork.getWidth(), juce::roundToInt(sourceHeight * sourceScale));
        };
        drawShellSlice(0, infoBandTop, 0, infoBandTop);
        drawShellSlice(infoBandTop, infoBandHeight, infoBandTop, 1);
        drawShellSlice(infoBandTop + infoBandHeight, artworkHeight - infoBandTop,
                       infoBandTop, artworkHeight - infoBandTop);
        {
            // Keep the added band in the same photographed lavender resin as
            // the original chassis, with its existing reflections and details.
            juce::Graphics::ScopedSaveState surfaceState(g);
            g.reduceClipRegion(px(65), py(infoBandTop), px(65 + 948) - px(65), py(infoBandTop + infoBandHeight) - py(infoBandTop));
            drawShellSlice(infoBandTop, infoBandHeight, infoBandTop, 20);
        }
    }
    void paint(juce::Graphics& g) override
    {
        paintShell(g);

        for (int i = 0; i < 3; ++i)
        {
            const float x = 94.0f + i * 13.5f;
            juce::Path stripe;
            stripe.startNewSubPath(x, 45); stripe.lineTo(x + 11, 45);
            stripe.lineTo(x + 1, 70); stripe.quadraticTo(x, 74, x - 4, 74);
            stripe.lineTo(x - 12, 74); stripe.closeSubPath();
            g.setColour(i == 0 ? lavender.brighter(0.35f) : i == 1 ? cyan : lime);
            g.fillPath(stripe);
        }
        g.setFont(displayFont(66)); g.setColour(cream.brighter(0.12f));
        g.drawFittedText("YOI-BOI", {145, 37, 193, 42}, juce::Justification::centredLeft, 1);
        g.setFont(font(11, true, true).withExtraKerningFactor(0.19f));
        const bool originalSound = callbacks.soundEngine && callbacks.soundEngine() < 4;
        g.drawText(originalSound ? "ORIGINAL SOUND" : "TALKING BASS SYNTH",
                   juce::Rectangle<int>(347, 43, 180, 18), juce::Justification::centredLeft);
        if (midiLit)
        {
            for (int radius = 19; radius >= 9; --radius)
            {
                g.setColour(lime.withAlpha(0.025f));
                g.fillEllipse(950.0f - radius, 66.5f - radius, radius * 2.0f, radius * 2.0f);
            }
            g.setGradientFill(juce::ColourGradient(juce::Colours::white, 947, 62, lime, 955, 75, false));
            g.fillEllipse(940.5f, 57, 19, 19);
        }
        text(g, "MIDI", { 931, 78, 39, 15 }, 10, midnight, true, juce::Justification::centred);

        if (page == modPage)
        {
            if (latestEngine)
            {
                const auto note = ui::modRoutingNoteBounds();
                text(g, "SUB PLAYS ON THE SUB OUTPUT", note, 11, lime, true, juce::Justification::centredRight);
                if (!subOutputActive)
                    text(g, "WHEN ENABLED IN YOUR HOST", note.translated(0, 13), 11, lime, true, juce::Justification::centredRight);
            }
            const std::array<const char*, modColumns> titles { "TALK", "PITCH", "TONE", "ATTACK / RELEASE" };
            for (int column = 0; column < modColumns; ++column)
            {
                const int x = modColumnX(column);
                text(g, titles[static_cast<size_t>(column)], { x, 158, modColumnWidth, 20 }, 15, cyan, true);
                g.setColour(cyan.withAlpha(.25f)); g.drawLine(float(x), 182, float(x + modColumnWidth), 182, 1);
            }
            for (const auto& field : modFields)
            {
                if (!field.control->isVisible()) continue;
                const auto bounds = field.control->getBounds();
                text(g, field.caption, {bounds.getX(), bounds.getY() - 17, bounds.getWidth(), 16}, 11, cream.withAlpha(0.72f), true);
                const auto id = field.control->getProperties().getWithDefault("parameterId", juce::String()).toString();
                if (callbacks.isParameterLocked && callbacks.isParameterLocked(id))
                {
                    const float width = juce::GlyphArrangement::getStringWidth(font(11, true), field.caption);
                    vfd::ui::drawPadlock(g, {bounds.getX() + width + 3, float(bounds.getY() - 14)}, true, cyan);
                }
            }
            if (statusUntil > juce::Time::getMillisecondCounterHiRes())
                text(g, status, {104, 339, 420, 20}, 11, cream, true);
            else if (!latestEngine)
                text(g, juce::String::fromUTF8("ORIGINAL SOUND · SIZE > USE LATEST SOUND TO EDIT MOD"), {104, 339, 662, 20}, 11, cream, true);
        }
        else if (page != libraryPage)
        {
            text(g, familyText.toUpperCase() + (page == shapePage ? "  /  SHAPE" : "  /  MOUTH MOTION"),
                 {104, 116, 330, 20}, 17, cyan, true);
            if (page == 0)
            {
                if (callbacks.waveform)
                {
                    const auto& samples = displayedWaveform;
                    float peak = 0.02f;
                    for (const auto sample : samples) peak = juce::jmax(peak, std::abs(sample));
                    for (int i = 0; i < static_cast<int>(samples.size()); ++i)
                    {
                        const float magnitude = std::abs(samples[static_cast<size_t>(i)]);
                        const float x = 104.0f + i * 5.2f;
                        const float half = 1.0f + juce::jmin(1.0f, magnitude / peak) * 16.0f;
                        g.setColour(cyan.withAlpha(0.12f));
                        g.drawLine(x, 352.0f - half, x, 352.0f + half, 4.5f);
                        g.setColour(cyan.withAlpha(magnitude > 0.004f ? 0.85f : 0.25f));
                        g.drawLine(x, 352.0f - half, x, 352.0f + half, 1.5f);
                    }
                }
                // The lock warning first, then a fresh message; otherwise the hint that the motion is editable.
                const auto prompt = allLocked ? juce::String(vfd::ui::allLockedMessage)
                                  : statusUntil > juce::Time::getMillisecondCounterHiRes() ? status
                                  : juce::String("CLICK THE MOTION TO SHAPE IT");
                text(g, prompt.toUpperCase(), ui::playPromptBounds(), 11, lime, true, juce::Justification::centredRight);
            }
            else
            {
                if (statusUntil > juce::Time::getMillisecondCounterHiRes())
                    text(g, status, ui::shapeSourceBounds(), 12, lime, true, juce::Justification::centredRight);
                else
                    text(g, "SOURCE: FM / " + juce::String(callbacks.fmRatio ? callbacks.fmRatio() : 2.0f, 1) + ":1",
                         ui::shapeSourceBounds(), 12, cyan.withAlpha(0.85f), true, juce::Justification::centredRight);
                g.setColour(cyan.withAlpha(0.27f)); g.drawLine(102, 310, 767, 310, 1);
                text(g, "POINT", { 103, 312, 70, 19 }, 14, cyan, true);
                text(g, "VOWEL", { 223, 312, 75, 19 }, 14, cyan, true);
                text(g, "BODY TIME", { 326, 312, 103, 19 }, 14, cyan, true);
                text(g, "CURVE", { 461, 312, 80, 19 }, 14, cyan, true);
                drawCaptionLock(g, poseId(), "VOWEL", 223, 312, 14, 19);
                drawCaptionLock(g, "body_time", "BODY TIME", 326, 312, 14, 19);
                drawCaptionLock(g, "curve", "CURVE", 461, 312, 14, 19);
            }
        }
        else
        {

            g.setColour(cyan.withAlpha(0.28f)); g.drawVerticalLine(569, 151, 363);
            text(g, "FOLDERS", {104, 273, 132, 18}, 10, cyan.withAlpha(0.85f), true);
            if (showingBounces)
            {
                text(g, juce::String::fromUTF8("CLICK TO LOAD · DRAG WAV TO DAW"), {254, 181, 300, 18}, 10, cream, true);
                if (bounceTotal == 0)
                    text(g, "Press BOUNCE to render variations of this sound.", { 254, 238, 300, 48 }, 13, cream.withAlpha(0.76f));
                text(g, juce::String(bounceReady) + " FILES", { 346, 347, 82, 20 }, 10, cyan, true);
            }
            else
            {
                text(g, "NAME", {263, 181, 149, 18}, 10, cyan.withAlpha(0.85f), true);
                text(g, "FOLDER", {421, 181, 74, 18}, 10, cyan.withAlpha(0.85f), true);
                text(g, "FAMILY", {500, 181, 52, 18}, 10, cyan.withAlpha(0.85f), true);
                if (filtered.empty()) text(g, "No sounds match this view.", { 252, 238, 302, 48 }, 13, cream.withAlpha(0.76f));
                text(g, juce::String(filtered.size()) + " SOUNDS", { 346, 347, 82, 20 }, 10, cyan, true);
            }
            text(g, statusUntil > juce::Time::getMillisecondCounterHiRes() ? status
                           : juce::String(edited ? "CURRENT SOUND *" : "CURRENT SOUND"), {587, 165, 138, 20}, 13, cyan, true);
            g.setFont(displayFont(21)); g.setColour(cream);
            g.drawText(patchName, juce::Rectangle<int>(587, 187, 171, 28), juce::Justification::centredLeft, true);
            text(g, familyText.toUpperCase(), {587, 214, 171, 19}, 13, cyan, true);
            g.setColour(cyan.withAlpha(0.28f)); g.drawLine(588, 238, 761, 238, 1);
            text(g, "BOUNCE VARIATIONS", {587, 244, 180, 20}, 13, cyan, true);
            // Two single lines, each shortened to fit, so a long folder name never spills.
            const auto statusLines = juce::StringArray::fromLines(bounceStatusText);
            for (int line = 0; line < juce::jmin(2, statusLines.size()); ++line)
                text(g, statusLines[line], ui::bounceStatusBounds(line), 10, cream.withAlpha(0.8f), true);
        }

        g.setColour(cyan.withAlpha(0.2f)); g.drawLine(103, 367, 767, 367, 1);
        text(g, "SUB", {104, 372, 31, 23}, 12, cyan, true);
        text(g, "LENGTH", {424, 372, 61, 23}, 12, cyan, true);
        text(g, "RIGHT-CLICK TO LOCK", { 634, 372, 135, 23 }, 10, juce::Colours::white.withAlpha(.75f), false, juce::Justification::centredRight);
        drawCaptionLock(g, "sub_mode", "SUB", 104, 372, 12, 23);
        drawCaptionLock(g, "length_feel", "LENGTH", 424, 372, 12, 23);
        drawCaptionLock(g, "glide_ms", "GLIDE", 408, 620, 15, 24);
        drawCaptionLock(g, "output_db", "OUTPUT", 709, 620, 15, 24);
        text(g, "GLIDE", { 408, 620, 55, 24 }, 15, midnight, true);
        text(g, "OUTPUT", { 709, 620, 62, 24 }, 15, midnight, true);
        drawMeters(g);
    }

    void resized() override
    {
        seatButton(zoom, {347, 65, 82, 24}); seatButton(close, {433, 65, 26, 24});
        for (int i = 0; i < 4; ++i) tabs[static_cast<size_t>(i)].setBounds(552 + i * 89, 44, 87, 37);
        newYoi.setBounds(820, 104, 202, 133);
        mutate.setBounds(820, 251, 202, 62);
        undo.setBounds(820, 331, 96, 60); redo.setBounds(925, 331, 97, 60);
        const auto row = ui::presetLayout(page);
        jassert(row.fits);
        presetName.setBounds(row.name); presetMenu.setBounds(row.dropdown); randomPreset.setBounds(row.shuffle);
        presetPrevious.setBounds(row.previous); presetNext.setBounds(row.next); presetSave.setBounds(row.save);
        presetName.getProperties().set("hero", ui::heroPresetPage(page));
        presetName.getProperties().set("modHeading", page == modPage);
        presetName.getProperties().set("libraryHeading", page == libraryPage);
        presetName.getProperties().set("fontSize", ui::heroPresetPage(page) ? ui::heroNamePx
                                                   : page == libraryPage ? ui::libraryTitlePx : ui::compactNamePx);
        family.setBounds(440, 110, 151, 27);
        favorite.setBounds(ui::favoriteBounds(page));
        seatButton(abA, {619, 153, 44, 22}); seatButton(abB, {665, 153, 44, 22}); seatButton(abCopy, {711, 153, 56, 22});
        const std::array<int, 6> centres { 132, 287, 442, 599, 757, 928 };
        for (int i = 0; i < 6; ++i) macros[static_cast<size_t>(i)]->setBounds(centres[static_cast<size_t>(i)] - 74, 426, 148, 160);
        oneShot.setBounds(72, 613, 111, 35); loop.setBounds(184, 613, 88, 35); sync.setBounds(306, 614, 82, 36);
        glide.setBounds(460, 616, 73, 31); preview.setBounds(576, 615, 98, 34); output.setBounds(776, 616, 67, 31);
        gesture.setBounds(page == 1 ? juce::Rectangle<int>(103, 179, 667, 130) : juce::Rectangle<int>(103, 178, 667, 155));
        selectedPoint.setBounds(102, 331, 110, 27); pose.setBounds(222, 331, 94, 27);
        bodyTime.setBounds(326, 331, 123, 27); curve.setBounds(460, 331, 114, 27);
        snap.setBounds(584, 329, 83, 31); resetShape.setBounds(674, 329, 95, 31);
        motionLock.setBounds(ui::shapeLockBounds());
        search.setBounds(104, 151, 316, 27);
        seatButton(viewSounds, {424, 152, 64, 25}); seatButton(viewBounces, {490, 152, 66, 25});
        save.setBounds(431, 341, 122, 27); load.setBounds(254, 341, 80, 27);
        for (int i = 0; i < 3; ++i) seatButton(libraryFilters[static_cast<size_t>(i)], {102, 182 + i * 29, 134, 25});
        folderList.setBounds(102, 293, 134, 71);
        library.setBounds(253, 201, 300, 136);
        bounceViewport.setBounds(ui::bounceViewportBounds());
        for (int i = 0; i < static_cast<int>(tiles.size()); ++i)
            tiles[static_cast<size_t>(i)].setBounds(ui::bounceTileBounds(i));
        seatButton(bounce8, {585, 267, 32, 24}); seatButton(bounce16, {619, 267, 34, 24});
        seatButton(bounceNew, {655, 267, 57, 24}); seatButton(bounceMutate, {714, 267, 55, 24});
        bounceGo.setBounds(584, 295, 100, 32); seatButton(bounceFolderButton, {689, 298, 78, 26});
        layoutModControls();
        subMode.setBounds(151, 370, 96, 27); lowCut.setBounds(257, 370, 145, 27);
        lengthFeel.setBounds(495, 370, 126, 27);
        if (infoButton) infoButton->setBounds(492, 668, 96, 38);

    }

    void showPage(int newPage)
    {
        idle.userInput(vfd::ui::monotonicMs());
        page = newPage;
        for (int i = 0; i < 4; ++i) tabs[static_cast<size_t>(i)].setToggleState(i == page, juce::dontSendNotification);
        gesture.setVisible(page == playPage || page == shapePage); gesture.setEditing(page == shapePage);
        favorite.setVisible(page != modPage);
        randomPreset.setVisible(true);
        family.setVisible(page == playPage || page == libraryPage);
        for (auto* c : std::array<juce::Component*, 7> { &selectedPoint, &pose, &bodyTime, &curve, &snap, &resetShape, &motionLock }) c->setVisible(page == shapePage);
        updateModControls();
        for (auto* c : std::array<juce::Component*, 3> { &abA, &abB, &abCopy }) c->setVisible(page == playPage);
        const bool onLibrary = page == libraryPage;
        for (auto* c : std::array<juce::Component*, 13> { &search, &load, &save, &folderList, &viewSounds, &viewBounces, &bounce8,
                                                          &bounce16, &bounceNew, &bounceMutate, &bounceGo, &bounceFolderButton, &library })
            c->setVisible(onLibrary);
        for (auto& b : libraryFilters) b.setVisible(onLibrary);
        updateLibraryView();
        if (onLibrary) refreshLibrary();
        if (page == shapePage) syncShapeInspector();
        resized(); repaint();
    }

    void drawCaptionLock(juce::Graphics& g, const juce::String& id, const juce::String& caption,
                         float x, float y, float size, float height)
    {
        if (!callbacks.isParameterLocked || !callbacks.isParameterLocked(id)) return;
        const auto width = juce::GlyphArrangement::getStringWidth(font(size, true), caption);
        vfd::ui::drawPadlock(g, {x + width + 3, y + (height - 10) * .5f}, true, cyan);
    }

    void drawMeters(juce::Graphics& g)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            const float level = ch == 0 ? meterL : meterR;
            const auto db = juce::Decibels::gainToDecibels(juce::jmax(level, 0.00001f), -60.0f);
            const auto count = juce::jlimit(0, 16, juce::roundToInt((db + 60) / 60 * 16));
            text(g, ch == 0 ? "L" : "R", { 857, 615 + ch * 17, 17, 17 }, 11, midnight, true);
            for (int i = 0; i < 16; ++i)
            {
                g.setColour(i < count ? (level >= 0.99f && i == 15 ? juce::Colours::salmon : i > 10 ? cyan : lime)
                                     : cobalt.withAlpha(0.44f));
                g.fillRect(882.0f + i * 7.65f, 620.0f + ch * 17.0f, 6.4f, 8.0f);
            }
        }
    }

    void toast(const juce::String& message) { status = message; statusUntil = juce::Time::getMillisecondCounterHiRes() + 2600;
        idle.userInput(vfd::ui::monotonicMs()); repaint(96, 108, 681, 295); }
    void mouseDown(const juce::MouseEvent&) override { idle.userInput(vfd::ui::monotonicMs()); }
    void mouseDrag(const juce::MouseEvent&) override { idle.userInput(vfd::ui::monotonicMs()); }
    void timerCallback() override {
        const int interval = idle.pollIntervalMs(isShowing());
        if (getTimerInterval() != interval) startTimer(interval);
        updateValues();
    }
    void updateValues()
    {
        const auto oldL = meterL, oldR = meterR, oldPhase = gesture.phase;
        const bool oldMidi = midiLit;
        bool parametersChanged = displayedParameters.size() != static_cast<size_t>(state.processor.getParameters().size());
        displayedParameters.resize(static_cast<size_t>(state.processor.getParameters().size()), -1);
        for (int i = 0; i < state.processor.getParameters().size(); ++i) {
            const auto value = state.processor.getParameters()[i]->getValue();
            auto& previous = displayedParameters[static_cast<size_t>(i)];
            if (value != previous) { parametersChanged = true; previous = value; }
        }
        patchName = callbacks.currentPatchName ? callbacks.currentPatchName() : "Bubble Trouble";
        edited = callbacks.isEdited && callbacks.isEdited();
        presetName.getProperties().set("patchName", patchName);
        presetName.getProperties().set("dirty", edited);
        presetName.setButtonText(patchName + (edited ? " *" : ""));
        familyText = callbacks.familyName ? callbacks.familyName() : "Rubber";
        const bool nowLatest = ! callbacks.soundEngine || callbacks.soundEngine() >= 4;
        if (nowLatest != latestEngine || pose.getNumItems() == 0)
        {
            latestEngine = nowLatest;
            gesture.latest = latestEngine;
            const juce::ScopedValueSetter<bool> rebuilding(updatingInspector, true);
            pose.clear(juce::dontSendNotification);
            if (latestEngine) { for (int v = 0; v < 9; ++v) pose.addItem(vowelLabel(v), v + 1); }
            else pose.addItemList(vowels, 1);
            syncShapeInspector();
        }
        subOutputActive = callbacks.subOutputActive && callbacks.subOutputActive();
        updateModControls();
        updateCompareAndBounce();
        const auto isSync = readActual(state, "sync", 1) >= 0.5f;
        sync.setToggleState(isSync, juce::dontSendNotification);
        // Swapping the Length attachment mid-drag would destroy the attachment
        // that opened the host gesture, so its end would go to the other
        // parameter. Wait until the drag (mouse or keyboard) has finished.
        if ((! lengthAttached || isSync != lastSync) && ! macros[4]->slider.isDragGestureActive())
        {
            lastSync = isSync; lengthAttached = true;
            attachMacro(4, isSync ? "length_division" : "length_ms");
        }
        const int feel = juce::jlimit(0, 2, juce::roundToInt(readActual(state, "length_feel", 0)));
        if (feel != lastFeel) { lastFeel = feel; macros[4]->slider.updateText(); }
        {
            const juce::ScopedValueSetter<bool> updating(updatingInspector, true);
            if (! subMode.isPopupActive()) subMode.setSelectedId(1 + juce::jlimit(0, 2, juce::roundToInt(readActual(state, "sub_mode", 1))), juce::dontSendNotification);
            if (! lengthFeel.isPopupActive()) lengthFeel.setSelectedId(feel + 1, juce::dontSendNotification);
            lowCut.setToggleState(readActual(state, "low_cut", 1) >= 0.5f, juce::dontSendNotification);
        }
        lengthFeel.setEnabled(isSync);
        const bool originalSound = callbacks.soundEngine && callbacks.soundEngine() < 3;
        subMode.setEnabled(! originalSound);
        lowCut.setEnabled(! originalSound);
        subMode.setTooltip(originalSound ? "Original sound preserved. Set SUB to zero to mute it, or choose SIZE > Use latest sound for new routing."
                                         : "Off mutes the sub. Direct bypasses distortion. Driven adds saturation.");
        lowCut.setTooltip(originalSound ? "Original sound preserved. SIZE > Use latest sound enables the new body filter."
                                        : "Remove low frequencies from the vowel body to leave room for the clean sub.");
        // Hidden, not greyed out, where this window can't be closed from inside (most hosts' docked views).
        close.setVisible(callbacks.requestClose && (! callbacks.canClose || callbacks.canClose()));
        if (auto* editor = findParentComponentOfClass<YoiBoiEditor>())
            zoom.setButtonText("SIZE " + juce::String(juce::roundToInt(editor->getWidth() * 100.0 / shellWidth)) + "%");
        updateExclusionIndicators(*this);
        oneShot.setToggleState(readActual(state, "loop", 0) < 0.5f, juce::dontSendNotification);
        loop.setToggleState(! oneShot.getToggleState(), juce::dontSendNotification);
        allLocked = true;
        for (int i = 0; i < 6; ++i)
        {
            const auto locked = callbacks.isLocked ? callbacks.isLocked(i) : fallbackLocks[static_cast<size_t>(i)];
            auto& macro = *macros[static_cast<size_t>(i)];
            macro.lock.setToggleState(locked, juce::dontSendNotification);
            const auto id = macro.slider.getProperties().getWithDefault("parameterId", juce::String()).toString();
            const bool parameterLocked = callbacks.isParameterLocked && callbacks.isParameterLocked(id);
            if (bool(macro.lock.getProperties().getWithDefault("parameterLocked", false)) != parameterLocked) {
                macro.lock.getProperties().set("parameterLocked", parameterLocked); macro.lock.repaint();
            }
            allLocked = allLocked && locked;
        }
        if (callbacks.isParameterLocked)
        {
            allLocked = true;
            for (const auto* id : { "mouth", "size", "bite", "dirt", "sub", "length_ms", "length_division",
                                   "start_pose", "body_pose", "end_pose", "body_time", "curve", "fmRatio", "fmIndex", "resonance",
                                   "vowel_start", "vowel_body", "vowel_end", "onset_glide", "consonant", "consonant_level",
                                   "pitch_env", "pitch_env_ms", "shaper", "squash" })
                allLocked = allLocked && callbacks.isParameterLocked(id);
        }
        newYoi.setEnabled(static_cast<bool>(callbacks.newYoi));
        newYoi.setButtonText("NEW YOI");
        newYoi.setTooltip(allLocked ? vfd::ui::allLockedMessage : vfd::ui::words::generate);
        mutate.setButtonText("MUTATE");
        const auto mouthLocked = callbacks.isLocked ? callbacks.isLocked(0) : fallbackLocks[0];
        const auto lengthLocked = callbacks.isLocked ? callbacks.isLocked(4) : fallbackLocks[4];
        motionLock.setEnabled(static_cast<bool>(callbacks.setLock));
        motionLock.setToggleState(mouthLocked && lengthLocked, juce::dontSendNotification);
        motionLock.setButtonText(mouthLocked != lengthLocked ? "MIXED" : mouthLocked ? "LOCKED" : "LOCK");
        mutate.setEnabled(! allLocked && static_cast<bool>(callbacks.mutate));
        undo.setEnabled(callbacks.undo && (! callbacks.canUndo || callbacks.canUndo()));
        redo.setEnabled(callbacks.redo && (! callbacks.canRedo || callbacks.canRedo()));
        favorite.setEnabled(static_cast<bool>(callbacks.toggleFavorite));
        const auto fav = callbacks.isFavorite && callbacks.isFavorite();
        favorite.setButtonText(fav ? "FAVORITED" : "FAVORITE");
        favorite.setToggleState(fav, juce::dontSendNotification);
        preview.setEnabled(callbacks.togglePreview && (! callbacks.externalNotesHeld || ! callbacks.externalNotesHeld()));
        const auto playing = callbacks.previewing && callbacks.previewing();
        preview.setButtonText(playing ? "STOP" : "PREVIEW");
        preview.setToggleState(playing, juce::dontSendNotification);
        save.setEnabled(static_cast<bool>(callbacks.presetSaveBackend));
        presetSave.setEnabled(static_cast<bool>(callbacks.presetSaveBackend));
        load.setEnabled(callbacks.loadPreset && library.getSelectedRow() >= 0 && library.getSelectedRow() < static_cast<int>(filtered.size()));
        randomPreset.setEnabled(static_cast<bool>(callbacks.loadPreset));
        family.setEnabled(static_cast<bool>(callbacks.setGenerationFamily));
        if (callbacks.generationFamily && ! family.isPopupActive())
        {
            const auto name = callbacks.generationFamily();
            for (int i = 0; i < family.getNumItems(); ++i)
                if (family.getItemText(i).equalsIgnoreCase(name)) family.setSelectedItemIndex(i, juce::dontSendNotification);
        }
        midiLit = callbacks.midiActive && callbacks.midiActive();
        meterL = ui::settledMeter(callbacks.outputLevelLeft ? callbacks.outputLevelLeft() : 0, meterL);
        meterR = ui::settledMeter(callbacks.outputLevelRight ? callbacks.outputLevelRight() : 0, meterR);
        const auto now = vfd::ui::monotonicMs();
        const bool moving = callbacks.audioActivity ? idle.markersMoving(*callbacks.audioActivity, now) : midiLit || meterL >= .001f || meterR >= .001f;
        bool waveChanged = false;
        if (moving) {
            const auto phase = callbacks.gesturePhase ? callbacks.gesturePhase() : -1;
            if (phase >= 0) gesture.phase = phase;
            if (callbacks.waveform) { const auto wave = callbacks.waveform(); waveChanged = wave != displayedWaveform; displayedWaveform = wave; }
        }
        if (juce::Time::getMillisecondCounterHiRes() > statusUntil)
            status = callbacks.statusText ? callbacks.statusText() : "LOCKS KEEP WHAT YOU LIKE";
        if (page == 1) syncShapeInspector();
        const bool showingToast = statusUntil > juce::Time::getMillisecondCounterHiRes();
        const auto signature = patchName + "|" + familyText + "|" + status + "|" + juce::String(int(latestEngine))
            + "|" + juce::String(int(subOutputActive)) + "|" + juce::String(int(allLocked)) + "|" + bounceStatusText;
        if (parametersChanged || signature != displayedSignature || displayedToast != showingToast) {
            repaint(96, 108, 681, 295);
#if JUCE_UNIT_TESTS
            getProperties().set("uiDisplayInvalidations", int(getProperties().getWithDefault("uiDisplayInvalidations", 0)) + 1);
#endif
        }
#if JUCE_UNIT_TESTS
        getProperties().set("uiMarkerPhase", gesture.phase);
        getProperties().set("uiPollInterval", getTimerInterval());
#endif
        if (parametersChanged || oldPhase != gesture.phase) gesture.repaint();
        if (waveChanged && page == playPage) repaint(103, 333, 667, 37);
        if (oldL != meterL || oldR != meterR) repaint(850, 610, 160, 45);
        if (oldMidi != midiLit) repaint(920, 43, 60, 55);
        displayedSignature = signature; displayedToast = showingToast;
        if (parametersChanged || signature != lastPresetSignature) {
            juce::String folder;
            if (callbacks.listPresets) for (const auto& item : callbacks.listPresets()) if (item.current) { folder = item.folder; break; }
            const auto tip = vfd::ui::presetTooltip(patchName, folder);
            presetName.setTooltip(tip); presetMenu.setTooltip(tip);
            lastPresetSignature = signature;
        }
    }
    juce::String poseId() const { return gesture.pointId(gesture.selected); }
    static juce::String vowelLabel(int vowel)
    {
        const std::array<const char*, 9> names { "EE", "EH", "AH", "OH", "OO", "IH", "UH", "AE", "ER" };
        return names[static_cast<size_t>(juce::jlimit(0, 8, vowel))];
    }
    // MOD: four columns, three caption/control rows; mode-only fields are absent.
    static constexpr int modColumns = 4, modColumnWidth = 158;
    static int modColumnX(int column) { return 103 + column * (modColumnWidth + 12); }
    static int modRowY(int row) { return 207 + row * 52; }
    struct ModField { juce::Component* control; juce::String caption; };
    std::vector<ModField> modFields;
    void layoutModControls()
    {
        modFields.clear();
        const auto visible = ui::modVisibility(juce::roundToInt(readActual(state, "talk_mode", 0)),
            readActual(state, "sync", 1) >= .5f, juce::roundToInt(readActual(state, "length_division", 0)),
            readActual(state, "pitch_env", 0), juce::roundToInt(readActual(state, "consonant", 0)));
        for (auto* c : modControls) c->getProperties().set("captionLock", true);
        meterBarsToggle.getProperties().set("captionLock", false);
        subResetToggle.getProperties().set("captionLock", false);
        const auto place = [&](juce::Component& c, const juce::String& label, int column, int row, int half = -1) {
            int x = modColumnX(column), width = modColumnWidth;
            if (half >= 0) { width = 75; x += half * 83; }
            c.setBounds(x, modRowY(row), width, 27); c.setVisible(page == modPage && latestEngine);
            modFields.push_back({&c, label});
        };
        place(talkModeBox, "MOTION", 0, 0);
        if (visible.syncedTalk) { place(talkRateBox, "RATE", 0, 1); place(talkFeelBox, "FEEL", 0, 2); }
        meterBarsToggle.setBounds(modColumnX(0) + 42, 155, 116, 27);
        meterBarsToggle.setVisible(page == modPage && latestEngine && visible.meterBars);
        place(bendSlider, "BEND", 1, 0); place(glideModeBox, "GLIDE", 1, 1);
        place(dropSlider, visible.pitchTime ? "PITCH" : "DROP / RISE", 1, 2, visible.pitchTime ? 0 : -1);
        if (visible.pitchTime) {
            place(dropTimeSlider, "TIME", 1, 2, 1);
            dropSlider.setBounds(ui::modPitchBounds());
            dropTimeSlider.setBounds(ui::modPitchTimeBounds());
        }
        place(shaperBox, "SHAPER", 2, 0); place(squashSlider, "SQUASH", 2, 1); place(widthSlider, "WIDTH", 2, 2);
        subResetToggle.setBounds(modColumnX(2) + 42, 155, 116, 27); subResetToggle.setVisible(page == modPage && latestEngine);
        place(onsetBox, "ONSET", 3, 0); place(consonantBox, visible.consonantLevel ? "BURST" : "CONSONANT", 3, 1, visible.consonantLevel ? 0 : -1);
        if (visible.consonantLevel) {
            place(consonantLevelSlider, "LEVEL", 3, 1, 1);
            consonantBox.setBounds(ui::modBurstBounds());
            consonantLevelSlider.setBounds(ui::modLevelBounds());
        }
        place(releaseSlider, "RELEASE", 3, 2);
        for (auto* c : modControls) {
            if (c == &meterBarsToggle || c == &subResetToggle) continue;
            const bool placed = std::any_of(modFields.begin(), modFields.end(), [c](const ModField& field) { return field.control == c; });
            if (!placed) c->setVisible(false);
        }
    }
    void updateModControls()
    {
        const juce::ScopedValueSetter<bool> updating(updatingInspector, true);
        for (const auto& entry : modCombos)
        {
            if (entry.box->isPopupActive()) continue;
            const int index = juce::jlimit(0, entry.count - 1, juce::roundToInt(readNormalised(state, entry.id, 0) * static_cast<float>(entry.count - 1)));
            entry.box->setSelectedId(index + 1, juce::dontSendNotification);
        }
        for (const auto& entry : modToggles)
            entry.button->setToggleState(readActual(state, entry.id, 0) >= 0.5f, juce::dontSendNotification);
        for (auto* control : modControls) control->setEnabled(latestEngine);
        layoutModControls();
    }
    void updateCompareAndBounce()
    {
        abActive = callbacks.abSlot ? callbacks.abSlot() : 0;
        abA.setToggleState(abActive == 0, juce::dontSendNotification);
        abB.setToggleState(abActive == 1, juce::dontSendNotification);
        for (auto* b : { &abA, &abB, &abCopy }) b->setEnabled(static_cast<bool>(callbacks.selectAbSlot));
        bounce8.setToggleState(bounceCount == 8, juce::dontSendNotification);
        bounce16.setToggleState(bounceCount == 16, juce::dontSendNotification);
        bounceNew.setToggleState(! bounceUsesMutate, juce::dontSendNotification);
        bounceMutate.setToggleState(bounceUsesMutate, juce::dontSendNotification);
        viewSounds.setToggleState(! showingBounces, juce::dontSendNotification);
        viewBounces.setToggleState(showingBounces, juce::dontSendNotification);
        const auto info = callbacks.bounceInfo ? callbacks.bounceInfo() : BounceInfo();
        bounceGo.setEnabled(static_cast<bool>(callbacks.startBounce) && ! info.running);
        bounceGo.setButtonText(info.running ? juce::String(info.done) + " / " + juce::String(info.total) : juce::String("BOUNCE"));
        bounceTotal = info.total;
        bounceTileContent.setSize(291, juce::jmax(1, (juce::jlimit(0, int(tiles.size()), info.total) + 1) / 2) * ui::bounceTileHeight);
        bounceReady = 0;
        for (int i = 0; i < static_cast<int>(tiles.size()); ++i)
        {
            auto& tile = tiles[static_cast<size_t>(i)];
            const bool exists = i < info.total;
            const auto file = exists && i < static_cast<int>(info.files.size()) ? info.files[static_cast<size_t>(i)] : juce::File();
            const bool ready = file != juce::File {} && ((tile.file == file && tile.ready) || file.existsAsFile());
            const auto label = exists && i < static_cast<int>(info.names.size()) ? info.names[static_cast<size_t>(i)] : juce::String();
            if (tile.ready != ready || tile.label != label || tile.file != file || tile.pending != (exists && ! ready && info.running))
            {
                tile.ready = ready; tile.label = label; tile.file = file; tile.pending = exists && ! ready && info.running;
                tile.setTooltip(label + "\n" + file.getFullPathName() + "\nClick to load. Drag WAV to your DAW.");
                tile.repaint();
            }
            bounceReady += ready ? 1 : 0;
            tile.setVisible(page == libraryPage && showingBounces && exists);
        }
        const auto folder = info.folder != juce::File {} ? info.folder
                          : bounceFolder != juce::File {} ? bounceFolder
                          : callbacks.defaultBounceFolder ? callbacks.defaultBounceFolder() : juce::File();
        bounceStatusText = info.running ? "RENDERING " + juce::String(info.done) + " OF " + juce::String(info.total)
                         : info.message.isNotEmpty() ? "BOUNCE STOPPED\n" + info.message.toUpperCase()
                         : info.total > 0 ? juce::String(bounceReady) + " FILES IN\n" + folder.getFileName().toUpperCase()
                         : "1 BAR AT THE HOST TEMPO, TO\n" + folder.getParentDirectory().getFileName().toUpperCase() + " / "
                           + folder.getFileName().toUpperCase();
    }
    void updateLibraryView()
    {
        const bool onLibrary = page == libraryPage;
        library.setVisible(onLibrary && ! showingBounces);
        load.setVisible(onLibrary && ! showingBounces);
        bounceViewport.setVisible(onLibrary && showingBounces);
        for (auto& tile : tiles) tile.setVisible(onLibrary && showingBounces && tile.number <= bounceTotal);
    }
    void updateExclusionIndicators(juce::Component& component)
    {
        auto id = component.getProperties().getWithDefault("parameterId", juce::String()).toString();
        if (&component == &pose) id = poseId();
        if (id.isNotEmpty())
        {
            const bool excluded = callbacks.isParameterLocked && callbacks.isParameterLocked(id);
            if (static_cast<bool>(component.getProperties().getWithDefault("randomExcluded", false)) != excluded)
            {
                component.getProperties().set("randomExcluded", excluded);
                if (dynamic_cast<juce::ComboBox*>(&component)) component.resized();
                component.repaint();
                if (bool(component.getProperties().getWithDefault("captionLock", false))) {
                    if (&component == &glide || &component == &output) repaint(400, 610, 450, 45);
                    else repaint(96, 108, 681, 295);
                }
            }
        }
        for (auto* child : component.getChildren()) updateExclusionIndicators(*child);
    }
    void syncShapeInspector()
    {
        if (pose.isPopupActive()) return;
        const juce::ScopedValueSetter<bool> scoped(updatingInspector, true);
        const int steps = latestEngine ? 8 : 4;
        pose.setSelectedId(1 + juce::jlimit(0, steps, juce::roundToInt(readNormalised(state, poseId(), 0) * static_cast<float>(steps))), juce::dontSendNotification);
    }

    void refreshLibrary()
    {
        const auto oldIndex = library.getSelectedRow();
        const auto oldId = oldIndex >= 0 && oldIndex < static_cast<int>(filtered.size()) ? filtered[static_cast<size_t>(oldIndex)].id : juce::String();
        // Library open and refresh pick up presets saved by other instances.
        // Existing entries keep their ids, so the selection survives.
        if (page == libraryPage && callbacks.rescanPresets) callbacks.rescanPresets();
        auto items = callbacks.listPresets ? callbacks.listPresets() : std::vector<PresetItem>();
        // Folder column: factory categories in bank order, then the user's subfolders.
        folderKeys.clear();
        for (const auto& p : items)
            if (p.folder.isNotEmpty() && p.folder != "Saved" && ! folderKeys.contains(p.folder))
                folderKeys.add(p.folder);
        folderModel.labels.clear();
        folderModel.tooltips.assign(folderKeys.begin(), folderKeys.end());
        for (const auto& key : folderKeys)
            folderModel.labels.push_back(key.startsWith("Saved/") ? "MY " + key.fromFirstOccurrenceOf("/", false, false).toUpperCase() : key.toUpperCase());
        if (activeFilter >= 3 + folderKeys.size()) activeFilter = 0;
        folderModel.active = activeFilter >= 3 ? activeFilter - 3 : -1;
        folderList.updateContent();
        folderList.repaint();
        filtered.clear();
        auto query = search.getText().trim();
        for (auto& p : items)
        {
            if (activeFilter == 1 && ! p.favorite) continue;
            if (activeFilter == 2 && ! p.user) continue;
            if (activeFilter >= 3 && p.folder != folderKeys[activeFilter - 3]) continue;
            if (query.isNotEmpty() && ! (p.name + " " + p.family + " " + p.folder + " " + p.tags.joinIntoString(" ")).containsIgnoreCase(query)) continue;
            filtered.push_back(std::move(p));
        }
        library.updateContent();
        library.deselectAllRows();
        for (int i = 0; i < static_cast<int>(filtered.size()); ++i)
            if (filtered[static_cast<size_t>(i)].id == oldId) library.selectRow(i);
        for (int i = 0; i < 3; ++i) libraryFilters[static_cast<size_t>(i)].setToggleState(i == activeFilter, juce::dontSendNotification);
        updateCompareAndBounce();
        updateLibraryView();
        library.repaint(); repaint();
    }
    int getNumRows() override { return static_cast<int>(filtered.size()); }
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (row < 0 || row >= static_cast<int>(filtered.size())) return;
        const auto& p = filtered[static_cast<size_t>(row)];
        if (selected) { g.setColour(cyan.withAlpha(0.18f)); g.fillRoundedRectangle(0, 1, static_cast<float>(width), height - 2.0f, 5); }
        g.setColour(cream.withAlpha(0.08f)); g.drawHorizontalLine(height - 1, 0, static_cast<float>(width));
        g.setFont(font(17)); g.setColour(selected ? cyan : cream);
        g.drawText(p.name, juce::Rectangle<int>(10, 0, 149, height), juce::Justification::centredLeft, true);
        if (p.favorite) { g.setColour(lime); g.fillEllipse(160.0f, height * 0.5f - 2.5f, 5, 5); }
        const auto folderText = p.user ? (p.folder.contains("/") ? p.folder.fromFirstOccurrenceOf("/", false, false) : juce::String("SAVED")) : p.folder;
        g.setFont(font(12)); g.setColour(cream.withAlpha(0.82f));
        g.drawText(folderText.toUpperCase(), juce::Rectangle<int>(168, 0, 74, height), juce::Justification::centredLeft, true);
        g.setFont(font(11)); g.setColour(cream.withAlpha(0.6f));
        g.drawText(p.family.toUpperCase(), juce::Rectangle<int>(247, 0, juce::jmax(0, width - 248), height), juce::Justification::centredLeft, true);
    }
    juce::String getTooltipForRow(int row) override
    {
        if (row < 0 || row >= static_cast<int>(filtered.size())) return {};
        const auto& item = filtered[static_cast<size_t>(row)];
        return vfd::ui::presetTooltip(item.name, item.folder) + "\n" + item.family;
    }

    void listBoxItemDoubleClicked(int, const juce::MouseEvent&) override { loadSelected(); }
    void loadSelected()
    {
        const auto selected = library.getSelectedRow();
        if (callbacks.loadPreset && selected >= 0 && selected < static_cast<int>(filtered.size()))
        {
            const auto item = filtered[static_cast<size_t>(selected)];
            callbacks.loadPreset(item.id); toast("Loaded " + item.name); refreshLibrary();
        }
    }
    std::vector<PresetItem> savedBank()
    {
        if (callbacks.rescanPresets) callbacks.rescanPresets();
        auto bank = callbacks.listPresets ? callbacks.listPresets() : std::vector<PresetItem>();
        bank.erase(std::remove_if(bank.begin(), bank.end(), [](const PresetItem& p) { return p.recent; }), bank.end());
        return bank; // Existing processor order is factory then USER, including USER subfolders.
    }
    void loadBankItem(const PresetItem& item)
    {
        if (!callbacks.loadPreset) return;
        callbacks.loadPreset(item.id); toast("Loaded " + item.name); refreshLibrary(); updateValues();
        for (int i = 0; i < static_cast<int>(filtered.size()); ++i)
            if (filtered[static_cast<size_t>(i)].id == item.id) library.selectRow(i);
    }
    void loadRandomPreset()
    {
        auto bank = savedBank();
        bank.erase(std::remove_if(bank.begin(), bank.end(), [](const PresetItem& p) { return p.current; }), bank.end());
        if (bank.empty()) { toast("No other saved presets"); return; }
        loadBankItem(bank[static_cast<size_t>(randomPicker.nextInt(static_cast<int>(bank.size())))]);
    }
    void stepPreset(int step)
    {
        if (!callbacks.loadPreset || step == 0) return;
        const auto bank = savedBank();
        const int count = static_cast<int>(bank.size());
        if (count == 0) { toast("No saved presets"); return; }
        int current = -1;
        for (int i = 0; i < count; ++i) if (bank[static_cast<size_t>(i)].current) current = i;
        const int next = current < 0 ? (step > 0 ? 0 : count - 1) : ((current + step) % count + count) % count;
        if (next == current) { toast("No other saved presets"); return; }
        loadBankItem(bank[static_cast<size_t>(next)]);
    }
    void showPresetMenu()
    {
        const auto bank = savedBank();
        juce::PopupMenu menu; menu.setLookAndFeel(theme.get());
        // Build the existing folder paths as stock native flyouts. No embedded menu panel.
        const auto addTree = [&](auto&& self, juce::PopupMenu& parent, const juce::String& path, bool user) -> void {
            juce::StringArray children;
            for (int i = 0; i < static_cast<int>(bank.size()); ++i)
            {
                const auto& item = bank[static_cast<size_t>(i)]; if (item.user != user) continue;
                auto folder = item.folder;
                if (user) folder = folder == "Saved" ? juce::String() : folder.fromFirstOccurrenceOf("Saved/", false, false);
                if (folder == path) parent.addItem(100 + i, item.name, true, item.current);
                else if (path.isEmpty() || folder.startsWith(path + "/")) {
                    const auto rest = path.isEmpty() ? folder : folder.substring(path.length() + 1);
                    children.addIfNotAlreadyThere(rest.upToFirstOccurrenceOf("/", false, false));
                }
            }
            for (const auto& child : children) { juce::PopupMenu sub; self(self, sub, path.isEmpty() ? child : path + "/" + child, user); parent.addSubMenu(child, sub); }
        };
        addTree(addTree, menu, {}, false);
        juce::PopupMenu user; addTree(addTree, user, {}, true);
        if (user.getNumItems() == 0) user.addItem("No saved presets yet", false, false, {});
        menu.addSeparator(); menu.addSubMenu("USER", user);
        menu.addSeparator(); menu.addItem(1, juce::String::fromUTF8("Save preset…"), static_cast<bool>(callbacks.presetSaveBackend));
        menu.addItem(2, "Show presets folder", static_cast<bool>(callbacks.presetDirectory));
        menu.showMenuAsync(vfd::ui::menuOptions(presetName), [safe = juce::Component::SafePointer<Impl>(this), keepLook = theme, bank](int result) {
            if (!safe) return;
            if (result == 1) safe->showSaveDialog();
            else if (result == 2 && safe->callbacks.presetDirectory) vfd::ui::revealPresetFolder(safe->callbacks.presetDirectory());
            else if (result >= 100 && result - 100 < static_cast<int>(bank.size())) safe->loadBankItem(bank[static_cast<size_t>(result - 100)]);
        });
    }
    void releaseSearch()
    {
        if (! search.hasKeyboardFocus(false)) return;
        auto* editor = findParentComponentOfClass<YoiBoiEditor>();
        if (editor != nullptr && editor->isShowing() && editor->getWantsKeyboardFocus()) editor->grabKeyboardFocus();
        else search.giveAwayKeyboardFocus();
    }
    void showSaveDialog()
    {
        if (!callbacks.presetSaveBackend) return;
        if (saveWindow) {
            if (auto* panel = dynamic_cast<vfd::ui::PresetSavePanel*>(saveWindow->getContentComponent())) panel->submit();
            if (saveWindow) saveWindow->toFront(true);
            return;
        }
        const juce::Component::SafePointer<Impl> safe(this);
        const auto backendFor = [safe](const juce::String& folder) -> vfd::ui::SaveBackend {
            return {
                [safe, folder](const std::string& name) { return safe && safe->callbacks.presetSaveBackend
                    && safe->callbacks.presetSaveBackend(folder).exists(name); },
                [safe, folder](const std::string& name, bool replace) -> vfd::ui::WriteResult {
                    if (!safe || !safe->callbacks.presetSaveBackend) return {false, "This device has closed."};
                    return safe->callbacks.presetSaveBackend(folder).writeAndVerify(name, replace);
                }
            };
        };
        juce::String folder;
        if (activeFilter >= 3 && activeFilter - 3 < folderKeys.size() && folderKeys[activeFilter - 3].startsWith("Saved/"))
            folder = folderKeys[activeFilter - 3].fromFirstOccurrenceOf("/", false, false);
        auto panel = std::make_unique<vfd::ui::PresetSavePanel>(backendFor(folder), patchName, chakraFace());
        auto* body = panel.get();
        body->setFolderField(folder, backendFor);
        body->folderEditor().setTextToShowWhenEmpty("Folder (blank = USER root)", cream);
        body->nameEditor().setInputRestrictions(64);
        body->folderEditor().setInputRestrictions(48);
        juce::DialogWindow::LaunchOptions options;
        options.dialogTitle = "Save YOI-BOI preset"; options.dialogBackgroundColour = ink;
        options.useNativeTitleBar = true; options.resizable = false; options.escapeKeyTriggersCloseButton = true;
        options.content.setOwned(panel.release()); saveWindow = options.launchAsync();
        const auto window = saveWindow;
        body->onCancel = [safe, window] { if (window) window->exitModalState(0); if (safe) safe->saveWindow = nullptr; };
        body->onSaved = [safe, window](const juce::String&) {
            if (window) window->exitModalState(1);
            if (!safe) return;
            safe->saveWindow = nullptr;
            safe->toast("Preset saved"); safe->refreshLibrary(); safe->updateValues();
        };
    }

    juce::AudioProcessorValueTreeState& state;
    EditorCallbacks callbacks;
    juce::Image shellArtwork, shellCache;
    std::unique_ptr<vfd::InfoButton> infoButton;
    std::unique_ptr<vfd::InfoOverlay> infoOverlay;
    std::shared_ptr<Theme> theme = std::make_shared<Theme>();
    std::array<juce::TextButton, 4> tabs;
    juce::TextButton newYoi, mutate, undo, redo, favorite, randomPreset, preview, zoom, close;
    juce::TextButton presetName, presetMenu, presetPrevious, presetNext, presetSave;
    ParameterButton oneShot, loop, sync, lowCut;
    ParameterCombo subMode, lengthFeel;
    juce::ComboBox family;
    std::array<std::unique_ptr<Macro>, 6> macros;
    std::array<std::unique_ptr<SliderAttachment>, 6> macroAttachments;
    std::unique_ptr<SliderAttachment> glideAttachment, outputAttachment, bodyAttachment, curveAttachment;
    FocusedSlider glide, output, bodyTime, curve;
    GestureCanvas gesture;
    juce::ComboBox selectedPoint;
    ParameterCombo pose;
    juce::TextButton snap, resetShape;
    juce::TextButton motionLock;
    std::array<juce::TextButton, 3> libraryFilters;
    // 0.2.0
    struct ModCombo { ParameterCombo* box; juce::String id; int count; };
    struct ModToggle { ParameterButton* button; juce::String id; };
    ParameterCombo talkModeBox, talkRateBox, talkFeelBox, glideModeBox, shaperBox, onsetBox, consonantBox;
    FocusedSlider bendSlider, dropSlider, dropTimeSlider, squashSlider, widthSlider, consonantLevelSlider, releaseSlider;
    ParameterButton meterBarsToggle, subResetToggle;
    std::vector<ModCombo> modCombos;
    std::vector<ModToggle> modToggles;
    std::vector<juce::Component*> modControls;
    std::vector<std::unique_ptr<SliderAttachment>> modAttachments;
    juce::TextButton abA, abB, abCopy;
    FolderListModel folderModel;
    juce::ListBox folderList;
    juce::StringArray folderKeys;
    juce::TextButton viewSounds, viewBounces, bounce8, bounce16, bounceNew, bounceMutate, bounceGo, bounceFolderButton;
    juce::Component bounceTileContent;
    juce::Viewport bounceViewport;
    std::array<BounceTile, 16> tiles;
    std::unique_ptr<juce::FileChooser> folderChooser;
    juce::File bounceFolder;
    juce::String bounceStatusText;
    int bounceCount = 8, bounceTotal = 0, bounceReady = 0, abActive = 0;
    bool bounceUsesMutate = false, showingBounces = false, latestEngine = false, subOutputActive = false;
    juce::TextEditor search;
    juce::ListBox library;
    juce::TextButton load, save;
    vfd::ui::Tooltips tooltip;
    vfd::ui::IdlePolicy idle;
    juce::Component::SafePointer<juce::DialogWindow> saveWindow;
    std::array<float, 128> displayedWaveform {};
    std::vector<float> displayedParameters;
    juce::String displayedSignature, lastPresetSignature;
    bool displayedToast = false;
    std::vector<PresetItem> filtered;
    juce::Random randomPicker;
    std::array<bool, 6> fallbackLocks { false, false, false, false, true, true };
    juce::String patchName, familyText, status;
    double statusUntil = 0;
    float meterL = 0, meterR = 0;
    bool edited = false;
    int page = 0, activeFilter = 0, lastFeel = -1;
    bool lengthAttached = false, lastSync = true, allLocked = false, updatingInspector = false, midiLit = false;
};

YoiBoiEditor::YoiBoiEditor(juce::AudioProcessor& ownerProcessor, juce::AudioProcessorValueTreeState& state, EditorCallbacks callbacks)
    : juce::AudioProcessorEditor(ownerProcessor)
{
    const juce::Component::SafePointer<YoiBoiEditor> safe(this);
    if (! callbacks.requestClose) callbacks.requestClose = [safe] { if (safe != nullptr) closeEditorWindow(*safe); };
    if (! callbacks.canClose) callbacks.canClose = [safe] { return safe != nullptr && canCloseEditorWindow(*safe); };
    if (! callbacks.audioSettings && juce::JUCEApplicationBase::isStandaloneApp())
        callbacks.audioSettings = [safe] {
            if (safe != nullptr)
                if (auto* window = deviceWindowFor(*safe)) window->showDeviceAudioSettings();
        };
    // Open at the saved size, or the largest size that fits this screen.
    int zoom = callbacks.editorZoom ? callbacks.editorZoom() : 100;
    if (zoom != 90 && zoom != 100 && zoom != 125 && zoom != 150) zoom = 100;
    impl = std::make_unique<Impl>(state, std::move(callbacks));
    addAndMakeVisible(*impl);
    addChildComponent(*impl->infoOverlay);
    setOpaque(false);
    setResizable(true, false);
    setResizeLimits(shellWidth * 9 / 10, shellHeight * 9 / 10, shellWidth * 3 / 2, shellHeight * 3 / 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio(static_cast<double>(shellWidth) / shellHeight);
    setSize(shellWidth * zoom / 100, shellHeight * zoom / 100);
    // Host keys: plain arrows step presets while the window is focused; everything else reaches the host.
    hostKeys = std::make_unique<vfd::HostKeys>(*this, [this](int step) { if (impl != nullptr) impl->stepPreset(step); });
    hostKeys->apply();
}

YoiBoiEditor::~YoiBoiEditor() { hostKeys.reset(); }

std::unique_ptr<juce::ComponentTraverser> YoiBoiEditor::createKeyboardFocusTraverser()
{
    return vfd::HostKeys::createTraverser();
}
void YoiBoiEditor::paint(juce::Graphics&) {}
void YoiBoiEditor::resized()
{
    if (impl == nullptr) return;
    const auto scale = juce::jmin(getWidth() / static_cast<float>(shellWidth), getHeight() / static_cast<float>(shellHeight));
    impl->infoOverlay->setEditorBounds(getLocalBounds(), {shellWidth, shellHeight}, scale);
    impl->setBounds(0, 0, designWidth, designHeight);
    impl->setTransform(juce::AffineTransform::scale(scale).translated((getWidth() - shellWidth * scale) * 0.5f - shellX * scale,
                                                                    (getHeight() - shellHeight * scale) * 0.5f - shellY * scale));
}
}
