#pragma once
#include "VfdUiKit.h"

namespace energy::ui {
class SaveLookAndFeel final : public vfd::ui::MenuLookAndFeel {
public:
    explicit SaveLookAndFeel(juce::Typeface::Ptr typeface)
        : MenuLookAndFeel(juce::Colour(0xff280a22),juce::Colour(0xffff52be),typeface),face(std::move(typeface))
    { applyPalette(*this); }

    static void applyPalette(juce::LookAndFeel& look) {
        const juce::Colour panel(0xff280a22),pearl(0xffffedf8),pink(0xffff52be),ink(0xff39102e),glass(0xff1f1427);
        look.setColour(juce::ResizableWindow::backgroundColourId,panel);
        look.setColour(juce::TextEditor::backgroundColourId,glass);
        look.setColour(juce::TextEditor::textColourId,pearl);
        look.setColour(juce::TextEditor::outlineColourId,juce::Colour(0xff764061));
        look.setColour(juce::TextEditor::focusedOutlineColourId,pink);
        look.setColour(juce::TextEditor::highlightColourId,pink.withAlpha(.35f));
        look.setColour(juce::TextEditor::highlightedTextColourId,pearl);
        look.setColour(juce::TextEditor::shadowColourId,juce::Colours::transparentBlack);
        look.setColour(juce::CaretComponent::caretColourId,pink);
        look.setColour(juce::Label::textColourId,pearl);
        look.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff4b163c));
        look.setColour(juce::TextButton::buttonOnColourId,pink);
        look.setColour(juce::TextButton::textColourOffId,pearl);
        look.setColour(juce::TextButton::textColourOnId,ink);
        look.setColour(juce::ComboBox::outlineColourId,pink.withAlpha(.55f));
        look.setColour(juce::PopupMenu::backgroundColourId,panel);
        look.setColour(juce::PopupMenu::textColourId,pearl);
        look.setColour(juce::PopupMenu::highlightedBackgroundColourId,pink);
        look.setColour(juce::PopupMenu::highlightedTextColourId,ink);
    }
    juce::Font getTextButtonFont(juce::TextButton&,int) override { return vfd::ui::textFont(face,14); }
private:
    juce::Typeface::Ptr face;
};

// Keep the shared save/retry/collision flow; replace only its local presentation.
class PresetSavePanel final : public vfd::ui::PresetSavePanel {
public:
    PresetSavePanel(vfd::ui::SaveBackend backend,const juce::String& name,juce::Typeface::Ptr face)
        : vfd::ui::PresetSavePanel(std::move(backend),name,face),look(std::move(face)) {
        // The shared collision menu retains this original look until its async callback finishes.
        SaveLookAndFeel::applyPalette(getLookAndFeel());
        setLookAndFeel(&look);
        inheritFieldPalette(nameEditor());inheritFieldPalette(folderEditor());
        for(auto* child:getChildren())if(auto* label=dynamic_cast<juce::Label*>(child))
            label->removeColour(juce::Label::textColourId);
    }
    ~PresetSavePanel() override { setLookAndFeel(nullptr); }
    void setFolderField(const juce::String& folder,std::function<vfd::ui::SaveBackend(const juce::String&)> factory) {
        vfd::ui::PresetSavePanel::setFolderField(folder,std::move(factory));
        inheritFieldPalette(folderEditor());
    }
    void paint(juce::Graphics& g) override { g.fillAll(findColour(juce::ResizableWindow::backgroundColourId)); }
private:
    static void inheritFieldPalette(juce::TextEditor& field) {
        field.removeColour(juce::TextEditor::backgroundColourId);
        field.removeColour(juce::TextEditor::textColourId);
        field.applyColourToAllText(field.findColour(juce::TextEditor::textColourId),false);
    }
    SaveLookAndFeel look;
};

// Scale the complete content, including type, fields, error copy and hit targets.
// The native dialog follows this component's size, including later editor resizes.
class PresetSaveContent final : public juce::Component {
public:
    PresetSaveContent(vfd::ui::SaveBackend backend,const juce::String& name,juce::Typeface::Ptr face)
        : panel(std::move(backend),name,std::move(face)) { addAndMakeVisible(panel);setScale(1.f); }
    void setScale(float scale) {
        panel.setTransform(juce::AffineTransform::scale(scale));
        setSize(juce::roundToInt(panel.getWidth()*scale),juce::roundToInt(panel.getHeight()*scale));
    }
    PresetSavePanel panel;
};
}
