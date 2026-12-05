#pragma once
#include "VfdUiKit.h"
#include <cmath>

namespace throwup::ui {
// Keep the shared save/retry/collision implementation; own only its presentation.
class PresetSavePanel final : public vfd::ui::PresetSavePanel, private juce::Value::Listener
{
public:
    PresetSavePanel (vfd::ui::SaveBackend backend, const juce::String& name,
                     juce::Typeface::Ptr face, juce::Typeface::Ptr titleFace)
        : vfd::ui::PresetSavePanel (std::move (backend), name, face), look (face, titleFace)
    {
        setLookAndFeel (&look);
        // Locate the unchanged shared controls before adding our printed labels.
        for (auto* child : getChildren()) {
            if (auto* label = dynamic_cast<juce::Label*> (child)) error = label;
            if (auto* button = dynamic_cast<juce::TextButton*> (child)) {
                if (button->getButtonText() == "Save") save = button;
                else if (button->getButtonText() == "Cancel") cancel = button;
            }
        }
        configureField (nameEditor());
        if (error != nullptr) {
            error->setFont (look.getAlertWindowFont());
            error->setColour (juce::Label::textColourId, cream);
            error->setBorderSize (juce::BorderSize<int> (0));
            // The shared panel uses dontSendNotification. Observe its text value
            // synchronously so a failure/retry resizes before the next paint,
            // including after the shared collision-menu callback.
            error->getTextValue().referTo (errorText);
            errorText.addListener (this);
        }
        configureLabel (heading, "SAVE PRESET", look.getAlertWindowTitleFont(), cream);
        configureLabel (nameLabel, "NAME", look.getAlertWindowFont(), amber);
        configureLabel (folderLabel, "FOLDER", look.getAlertWindowFont(), amber);
        ready = true;
        applyEditorScale (1.0f);
    }

    ~PresetSavePanel() override
    {
        errorText.removeListener (this);
        setLookAndFeel (nullptr);
    }

    void setFolderField (const juce::String& folder,
                         std::function<vfd::ui::SaveBackend (const juce::String&)> factory)
    {
        vfd::ui::PresetSavePanel::setFolderField (folder, std::move (factory));
        configureField (folderEditor());
        resized();
    }

    // Transform the whole layout, including text, caret, selection and targets.
    void applyEditorScale (float scale)
    {
        editorScale = scale;
        resized();
    }

    void resized() override
    {
        if (! ready) { vfd::ui::PresetSavePanel::resized(); return; }
        if (layingOut) return;
        const juce::ScopedValueSetter<bool> guard (layingOut, true);
        constexpr int width = 440, margin = 16, fieldWidth = width - 2 * margin;
        const bool hasError = error != nullptr && error->getText().isNotEmpty();
        heading.setText (hasError ? "PRESET NOT SAVED" : "SAVE PRESET", juce::dontSendNotification);
        place (heading, { margin, 12, fieldWidth, 26 });
        place (nameLabel, { margin, 44, fieldWidth, 18 });
        place (nameEditor(), { margin, 64, fieldWidth, 30 });
        const bool hasFolder = folderEditor().isVisible();
        folderLabel.setVisible (hasFolder);
        int bottom = 94;
        if (hasFolder) {
            place (folderLabel, { margin, 102, fieldWidth, 18 });
            place (folderEditor(), { margin, 122, fieldWidth, 30 });
            bottom = 152;
        }
        if (error != nullptr) {
            error->setVisible (hasError);
            if (hasError) {
                juce::AttributedString message;
                message.append (error->getText(), look.getAlertWindowFont(), cream);
                juce::TextLayout lines;
                lines.createLayout (message, (float) fieldWidth);
                const int height = juce::jmax (18, (int) std::ceil (lines.getHeight()) + 2);
                place (*error, { margin, bottom + 8, fieldWidth, height });
                bottom += 8 + height;
            }
        }
        if (save != nullptr) place (*save, { width - margin - 168, bottom + 12, 78, 27 });
        if (cancel != nullptr) place (*cancel, { width - margin - 80, bottom + 12, 80, 27 });
        setSize (juce::roundToInt (width * editorScale), juce::roundToInt ((bottom + 51) * editorScale));
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (panel);
        g.setColour (amber.withAlpha (.6f));
        g.drawRect (getLocalBounds().toFloat().reduced (.5f * editorScale), editorScale);
    }

private:
    inline static const juce::Colour cream { 0xffffeed3 }, amber { 0xffffca70 };
    inline static const juce::Colour orange { 0xffff9d43 }, panel { 0xff291209 }, ink { 0xff55240d };

    class Look final : public vfd::ui::MenuLookAndFeel
    {
    public:
        Look (juce::Typeface::Ptr face, juce::Typeface::Ptr titleFace)
            : MenuLookAndFeel (panel, orange, face), normal (face), title (titleFace)
        {
            setColour (juce::TextEditor::backgroundColourId, panel.darker (.25f));
            setColour (juce::TextEditor::textColourId, cream);
            setColour (juce::TextEditor::outlineColourId, amber.withAlpha (.5f));
            setColour (juce::TextEditor::focusedOutlineColourId, orange);
            setColour (juce::TextEditor::highlightColourId, amber.withAlpha (.4f));
            setColour (juce::TextEditor::highlightedTextColourId, cream);
            setColour (juce::CaretComponent::caretColourId, cream);
            setColour (juce::TextButton::textColourOffId, ink);
            setColour (juce::TextButton::textColourOnId, ink);
            setColour (juce::PopupMenu::textColourId, cream);
            setColour (juce::PopupMenu::highlightedTextColourId, ink);
            setColour (juce::TooltipWindow::textColourId, cream);
        }
        juce::Font getAlertWindowFont() override { return font (14.0f); }
        juce::Font getAlertWindowMessageFont() override { return font (16.0f); }
        juce::Font getAlertWindowTitleFont() override { return juce::Font (juce::FontOptions (title).withHeight (20.0f)); }
        juce::Font getTextButtonFont (juce::TextButton&, int height) override { return font (height * .56f); }
        juce::Font getLabelFont (juce::Label& label) override { return label.getFont(); }
        juce::Font getPopupMenuFont() override { return font (17.0f); }
        void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                   const juce::Colour&, bool over, bool down) override
        {
            const auto cap = button.getLocalBounds().toFloat().reduced (1.0f);
            const auto top = button.getButtonText() == "Save" ? amber : cream;
            g.setGradientFill ({ top, 0, cap.getY(), juce::Colour (0xffd8b98e), 0, cap.getBottom(), false });
            g.fillRoundedRectangle (cap, 4.0f);
            g.setColour (over || button.hasKeyboardFocus (true) ? orange : ink);
            g.drawRoundedRectangle (cap, 4.0f, 1.0f);
            vfd::ui::paintHeld (g, cap, down);
        }
    private:
        juce::Font font (float height) const { return juce::Font (juce::FontOptions (normal).withHeight (height)); }
        juce::Typeface::Ptr normal, title;
    } look;
    class ErrorText final : public juce::Value::ValueSource
    {
    public:
        juce::var getValue() const override { return text; }
        void setValue (const juce::var& value) override
        {
            if (text == value) return;
            text = value;
            sendChangeMessage (true);
        }
    private:
        juce::var text { juce::String() };
    };
    juce::Value errorText { new ErrorText };
    juce::Label heading, nameLabel, folderLabel;
    juce::Label* error = nullptr;
    juce::TextButton* save = nullptr;
    juce::TextButton* cancel = nullptr;
    float editorScale = 1.0f;
    bool ready = false, layingOut = false;

    void valueChanged (juce::Value&) override { resized(); }
    void place (juce::Component& child, juce::Rectangle<int> bounds)
    {
        child.setBounds (bounds);
        child.setTransform (juce::AffineTransform::scale (editorScale));
    }
    void configureField (juce::TextEditor& field)
    {
        // Override the shared panel's explicit navy/white field colours.
        field.setColour (juce::TextEditor::backgroundColourId, panel.darker (.25f));
        field.setColour (juce::TextEditor::textColourId, cream);
        field.applyFontToAllText (look.getAlertWindowMessageFont());
    }
    void configureLabel (juce::Label& label, const juce::String& text,
                         const juce::Font& font, juce::Colour colour)
    {
        label.setText (text, juce::dontSendNotification);
        label.setFont (font);
        label.setColour (juce::Label::textColourId, colour);
        label.setBorderSize (juce::BorderSize<int> (0));
        label.setMinimumHorizontalScale (1.0f);
        label.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (label);
    }
};
} // namespace throwup::ui
