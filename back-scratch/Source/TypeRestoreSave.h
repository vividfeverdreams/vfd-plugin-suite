#pragma once
#include "VfdInfo.h"

namespace backScratch::typeRestore {
// The shared panel hard-codes navy paint and owns its popup look. Keep the
// shared SaveFlow/backend, with a local presentation so no suite code changes.
class SaveLookAndFeel final : public vfd::ui::MenuLookAndFeel {
public:
    SaveLookAndFeel(juce::Typeface::Ptr faceIn, float scaleIn)
        : MenuLookAndFeel(vfd::themeFor("BACK-SCRATCH").socket,
                          vfd::themeFor("BACK-SCRATCH").text, faceIn),
          face(std::move(faceIn)), scale(scaleIn)
    {
        setColour(juce::PopupMenu::textColourId, theme.text);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, theme.keyTop);
        setColour(juce::PopupMenu::highlightedTextColourId, theme.keyInk);
        setColour(juce::TextEditor::backgroundColourId, theme.panel);
        setColour(juce::TextEditor::textColourId, theme.text);
        setColour(juce::TextEditor::highlightColourId, theme.accent.withAlpha(0.3f));
        setColour(juce::TextEditor::highlightedTextColourId, theme.text);
        setColour(juce::TextEditor::outlineColourId, theme.line);
        setColour(juce::TextEditor::focusedOutlineColourId, theme.accent);
        setColour(juce::CaretComponent::caretColourId, theme.accent);
        setColour(juce::Label::textColourId, theme.text);
        setColour(juce::TextButton::textColourOffId, theme.keyInk);
        setColour(juce::TextButton::textColourOnId, theme.keyInk);
    }
    juce::Font textFont(float height) const { return vfd::font(face, height * scale); }
    juce::Font getPopupMenuFont() override { return textFont(16); }
    juce::Font getTextButtonFont(juce::TextButton&, int) override { return textFont(14); }
    juce::Font getLabelFont(juce::Label&) override { return textFont(14); }
    void drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour&,
                              bool over, bool down) override
    {
        const auto socket = button.getLocalBounds().toFloat().reduced(scale);
        g.setColour(theme.socket.darker(0.6f));
        g.fillRoundedRectangle(socket, 7 * scale);
        const auto cap = socket.reduced(2 * scale).translated(0, down ? scale : 0);
        g.setGradientFill(juce::ColourGradient(over ? theme.keyTop.brighter(0.12f) : theme.keyTop,
                                              cap.getTopLeft(), theme.keyBottom, cap.getBottomLeft(), false));
        g.fillRoundedRectangle(cap, 5 * scale);
        g.setColour(juce::Colours::white.withAlpha(down ? 0.30f : 0.75f));
        g.drawRoundedRectangle(cap.reduced(0.5f * scale), 4.5f * scale, scale);
        if (!button.isEnabled()) {
            g.setColour(theme.socket.withAlpha(0.4f));
            g.fillRoundedRectangle(socket, 7 * scale);
        }
    }
    const vfd::Theme theme = vfd::themeFor("BACK-SCRATCH");
    juce::Typeface::Ptr face;
    float scale;
};

class PresetSavePanel final : public juce::Component {
public:
    PresetSavePanel(vfd::ui::SaveBackend files, const juce::String& initialName,
                    juce::Typeface::Ptr face, float scale)
        : ownLook(std::make_shared<SaveLookAndFeel>(std::move(face), scale)), backend(std::move(files))
    {
        setLookAndFeel(ownLook.get());
        name.setText(initialName, false);
        name.setTitle("Preset name");
        name.setWantsKeyboardFocus(true);
        vfd::HostKeys::allowFocus(name);
        error.setMinimumHorizontalScale(1);
        error.setJustificationType(juce::Justification::topLeft);
        error.setTooltip({});
        save.setButtonText("Save"); cancel.setButtonText("Cancel");
        for (juce::Component* c : std::array<juce::Component*, 4>{&name, &error, &save, &cancel})
            addAndMakeVisible(c);
        save.setWantsKeyboardFocus(false); cancel.setWantsKeyboardFocus(false);
        save.onClick = [this] { submit(); }; name.onReturnKey = [this] { submit(); };
        cancel.onClick = [this] { flow.cancel(); if (onCancel) onCancel(); };
        name.onEscapeKey = cancel.onClick;
        name.onTextChange = [this] { error.setText({}, juce::dontSendNotification); };
        setEditorScale(scale);
    }
    ~PresetSavePanel() override { setLookAndFeel(nullptr); }
    void setFolderField(const juce::String& initialFolder,
                         std::function<vfd::ui::SaveBackend(const juce::String&)> factory)
    {
        backendForFolder = std::move(factory);
        folder.setText(initialFolder, false); folder.setTitle("Preset folder");
        vfd::HostKeys::allowFocus(folder);
        folder.onReturnKey = [this] { submit(); }; folder.onEscapeKey = cancel.onClick;
        addAndMakeVisible(folder);
        setEditorScale(ownLook->scale);
    }
    void setEditorScale(float scale)
    {
        ownLook->scale = scale;
        name.setFont(ownLook->textFont(14)); folder.setFont(ownLook->textFont(14));
        error.setFont(ownLook->textFont(14));
        name.setBorder(juce::BorderSize<int>(px(1), px(5), px(1), px(5)));
        folder.setBorder(name.getBorder());
        setSize(px(440), px(folder.isVisible() ? 200 : 160));
        resized(); repaint();
    }
    void resized() override
    {
        name.setBounds(px(12), px(12), getWidth() - px(24), px(30));
        if (folder.isVisible()) folder.setBounds(px(12), px(46), getWidth() - px(24), px(30));
        error.setBounds(px(12), px(folder.isVisible() ? 80 : 46), getWidth() - px(24), px(64));
        save.setBounds(getWidth() - px(180), getHeight() - px(38), px(78), px(27));
        cancel.setBounds(getWidth() - px(92), getHeight() - px(38), px(80), px(27));
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(ownLook->theme.socket);
        g.setColour(ownLook->theme.line);
        g.drawRect(getLocalBounds(), px(1));
    }
    void submit()
    {
        if (flow.stage == vfd::ui::SaveStage::collision) return;
        if (backendForFolder) backend = backendForFolder(folder.getText());
        flow.name = name.getText().toStdString(); flow.submit(backend);
        if (flow.stage != vfd::ui::SaveStage::collision) { refresh(); return; }
        refresh();
        juce::PopupMenu menu;
        menu.addItem(1, "Replace"); menu.addItem(2, "Save a copy"); menu.addItem(3, "Cancel");
        juce::Component::SafePointer<PresetSavePanel> safe(this);
        menu.setLookAndFeel(ownLook.get());
        menu.showMenuAsync(vfd::ui::menuOptions(save).withInitiallySelectedItem(2),
            [safe, keepLookAlive = ownLook](int result) {
                if (!safe) return;
                safe->flow.choose(result == 1 ? vfd::ui::CollisionChoice::replace
                    : result == 2 ? vfd::ui::CollisionChoice::copy : vfd::ui::CollisionChoice::cancel, safe->backend);
                safe->refresh();
            });
    }
    const vfd::ui::SaveFlow& state() const noexcept { return flow; }
    juce::TextEditor& nameEditor() noexcept { return name; }
    juce::TextEditor& folderEditor() noexcept { return folder; }
    std::function<void(const juce::String&)> onSaved;
    std::function<void()> onCancel;
private:
    int px(float value) const { return juce::roundToInt(value * ownLook->scale); }
    void refresh()
    {
        name.setEnabled(flow.stage != vfd::ui::SaveStage::collision);
        folder.setEnabled(flow.stage != vfd::ui::SaveStage::collision);
        save.setEnabled(flow.stage != vfd::ui::SaveStage::collision);
        error.setText(juce::String::fromUTF8(flow.reason.c_str()), juce::dontSendNotification);
        error.setTooltip(error.getText());
        if (flow.stage == vfd::ui::SaveStage::saved && !completionDelivered) {
            completionDelivered = true;
            if (onSaved) onSaved(juce::String::fromUTF8(flow.savedName.c_str()));
        }
    }
    std::shared_ptr<SaveLookAndFeel> ownLook;
    bool completionDelivered = false;
    vfd::ui::SaveBackend backend;
    vfd::ui::SaveFlow flow;
    juce::TextEditor name, folder;
    std::function<vfd::ui::SaveBackend(const juce::String&)> backendForFolder;
    juce::Label error;
    juce::TextButton save, cancel;
};

inline juce::Component::SafePointer<juce::DialogWindow> showPresetSave(vfd::ui::SaveBackend backend,
    const juce::String& initialName, std::function<void(const juce::String&)> saved,
    juce::Typeface::Ptr face, float scale)
{
    auto panel = std::make_unique<PresetSavePanel>(std::move(backend), initialName, std::move(face), scale);
    auto* body = panel.get();
    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle = "Save preset";
    options.dialogBackgroundColour = vfd::themeFor("BACK-SCRATCH").socket;
    options.useNativeTitleBar = true; options.resizable = false; options.escapeKeyTriggersCloseButton = true;
    options.content.setOwned(panel.release());
    juce::Component::SafePointer<juce::DialogWindow> window(options.launchAsync());
    body->onCancel = [window] { if (window) window->exitModalState(0); };
    body->onSaved = [window, saved = std::move(saved)](const juce::String& name) {
        if (window) window->exitModalState(1);
        if (saved) saved(name);
    };
    return window;
}
}
