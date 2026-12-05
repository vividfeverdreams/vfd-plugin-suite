#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include <array>
#include "VfdHostKeys.h"
#include "VfdPresetFiles.h"

namespace vfd::ui {
inline juce::Font textFont(juce::Typeface::Ptr face, float requested, float floor = minimumTextPx, float scale = 1.0f)
{
    const auto height = scaled(juce::jmax(floor, requested), scale);
    return juce::Font(face != nullptr ? juce::FontOptions(face).withHeight(height) : juce::FontOptions(height));
}
// Numbers use the supplied plug-in face, size and natural glyph advances, like every other label.
inline juce::Font numberFont(juce::Typeface::Ptr face, float requested = controlTextPx, float scale = 1.0f)
{
    return textFont(face, requested, controlTextPx, scale);
}
inline juce::Colour screenText(juce::Colour requested, juce::Colour navy)
{
    // Return opaque text; alpha on top of another component must not dim it again.
    const auto minimum = navy.interpolatedWith(juce::Colours::white, unselectedWhite);
    return juce::Colour(juce::jmax(requested.getRed(), minimum.getRed()),
                        juce::jmax(requested.getGreen(), minimum.getGreen()),
                        juce::jmax(requested.getBlue(), minimum.getBlue()));
}
inline juce::String fittedLabel(const juce::String& full, const juce::String& shortForm, const juce::Font& font, float width)
{
    return juce::String::fromUTF8(fitLabel(full.toStdString(), shortForm.toStdString(), width,
        [&font](const std::string& s) { return juce::GlyphArrangement::getStringWidth(font, juce::String::fromUTF8(s.c_str())); }).c_str());
}
inline void drawLabel(juce::Graphics& g, const juce::String& full, const juce::String& shortForm,
                      juce::Rectangle<float> bounds, const juce::Font& font, juce::Justification align = juce::Justification::centred)
{
    g.setFont(font); g.drawText(fittedLabel(full, shortForm, font, bounds.getWidth()), bounds, align, false);
}
struct PresetRow {
    juce::Rectangle<int> name, dropdown, shuffle, previous, next, save;
    bool fits = false;
};
inline PresetRow presetRow(juce::Rectangle<int> screen, float scale = 1.0f)
{
    const auto key = juce::roundToInt(scaled(keyTargetPx, scale)), gap = juce::roundToInt(scaled(3, scale));
    auto row = screen.reduced(juce::roundToInt(scaled(8, scale))).removeFromTop(key);
    PresetRow r;
    r.save = row.removeFromRight(juce::roundToInt(scaled(44, scale))); row.removeFromRight(gap);
    r.next = row.removeFromRight(key); row.removeFromRight(gap);
    r.previous = row.removeFromRight(key); row.removeFromRight(gap);
    r.shuffle = row.removeFromRight(key); row.removeFromRight(gap);
    r.dropdown = row.removeFromRight(key); r.name = row;
    r.fits = r.name.getWidth() >= juce::roundToInt(scaled(60, scale)) && screen.getHeight() >= key + 16 * scale;
    return r; // if !fits: re-layout the screen; never reduce text or overlap keys
}
inline juce::Rectangle<int> infoKeyBounds(juce::Rectangle<int> footer, float scale = 1.0f)
{
    return juce::Rectangle<int>(juce::roundToInt(72 * scale), juce::roundToInt(27 * scale)).withCentre(footer.getCentre());
}
inline void paintHeld(juce::Graphics& g, juce::Rectangle<float> art, bool down, float corner = 3)
{
    if (down) { g.setColour(juce::Colours::black.withAlpha(0.14f)); g.fillRoundedRectangle(art, corner); }
}

// Keeps the painted art at its old parent bounds; the button occupies a larger,
// explicitly allocated non-overlapping cell. If it cannot fit, re-space the row.
class SmallKey : public juce::Button {
public:
    using Painter = std::function<void(juce::Graphics&, juce::Rectangle<float>, bool over, bool down)>;
    SmallKey(const juce::String& title, Painter draw) : Button(title), painter(std::move(draw)) { setWantsKeyboardFocus(false); }
    bool setSeat(juce::Rectangle<int> artInParent, juce::Rectangle<int> freeCell, float scale = 1.0f) {
        const auto minimum = juce::roundToInt(scaled(keyTargetPx, scale));
        auto hit = artInParent.withSizeKeepingCentre(juce::jmax(minimum, artInParent.getWidth()), juce::jmax(minimum, artInParent.getHeight()));
        if (!freeCell.contains(hit)) return false;
        setBounds(hit); art = artInParent.translated(-hit.getX(), -hit.getY()).toFloat(); return true;
    }
    juce::Rectangle<float> artBounds() const noexcept { return art; }
    void paintButton(juce::Graphics& g, bool over, bool down) override { if (painter) painter(g, art, over, down); paintHeld(g, art, down); }
private:
    Painter painter;
    juce::Rectangle<float> art;
};

inline void drawPadlock(juce::Graphics& g, juce::Point<float> rightOfLabel, bool locked, juce::Colour accent, float scale = 1.0f)
{
    if (!locked) return;
    juce::Graphics::ScopedSaveState state(g);
    g.addTransform(juce::AffineTransform::scale(scale).translated(rightOfLabel.x, rightOfLabel.y));
    g.setColour(accent); g.drawRoundedRectangle(2.5f, 0.8f, 5, 6, 2.3f, 1.3f);
    g.fillRoundedRectangle(1, 4.5f, 8, 5.5f, 1.2f);
}
inline void drawDie(juce::Graphics& g, juce::Rectangle<float> bounds, juce::Colour lime, juce::Colour ink)
{
    auto b = bounds.withSizeKeepingCentre(juce::jmin(bounds.getWidth(), bounds.getHeight()), juce::jmin(bounds.getWidth(), bounds.getHeight()));
    g.setColour(lime); g.fillRoundedRectangle(b, b.getWidth() * 0.18f); g.setColour(ink);
    for (auto point : { juce::Point<float>(.27f,.27f), {.73f,.27f}, {.5f,.5f}, {.27f,.73f}, {.73f,.73f} })
        g.fillEllipse(juce::Rectangle<float>(b.getWidth()*.13f,b.getWidth()*.13f).withCentre(b.getPosition()+point*b.getWidth()));
}
inline void drawShuffle(juce::Graphics& g, juce::Rectangle<float> b, juce::Colour colour, bool mutate = false)
{
    juce::Path p;
    const auto x=b.getX(), y=b.getY(), w=b.getWidth(), h=b.getHeight();
    if(mutate) {
        for(float yy:{.25f,.75f}) {
            p.startNewSubPath(x,y+h*yy);
            p.cubicTo(x+w*.25f,y+h*(yy-.2f),x+w*.25f,y+h*(yy+.2f),x+w*.5f,y+h*yy);
            p.cubicTo(x+w*.75f,y+h*(yy-.2f),x+w*.75f,y+h*(yy+.2f),x+w,y+h*yy);
            p.startNewSubPath(x+w*.8f,y+h*(yy-.12f));p.lineTo(x+w,y+h*yy);p.lineTo(x+w*.8f,y+h*(yy+.12f));
        }
        g.setColour(colour);g.strokePath(p,juce::PathStrokeType(1.5f));return;
    }
    p.startNewSubPath(x,y+h*.25f); p.cubicTo(x+w*.4f,y+h*.25f,x+w*.6f,y+h*.75f,x+w,y+h*.75f);
    p.startNewSubPath(x,y+h*.75f); p.cubicTo(x+w*.4f,y+h*.75f,x+w*.6f,y+h*.25f,x+w,y+h*.25f);
    for (float yy : {.25f,.75f}) { p.startNewSubPath(x+w*.8f,y+h*(yy-.15f));p.lineTo(x+w,y+h*yy);p.lineTo(x+w*.8f,y+h*(yy+.15f)); }
    g.setColour(colour);g.strokePath(p,juce::PathStrokeType(1.5f));
}

inline void drawMutate(juce::Graphics& g, juce::Rectangle<float> b, juce::Colour colour) { drawShuffle(g,b,colour,true); }

class MenuLookAndFeel : public juce::LookAndFeel_V4 {
public:
    MenuLookAndFeel(juce::Colour screen, juce::Colour accent, juce::Typeface::Ptr typeface = {}) : navy(screen), face(std::move(typeface)) {
        setColour(juce::PopupMenu::backgroundColourId, navy);
        setColour(juce::PopupMenu::textColourId, screenText(juce::Colours::white, navy));
        setColour(juce::PopupMenu::highlightedBackgroundColourId, accent);
        setColour(juce::PopupMenu::highlightedTextColourId, navy);
        setColour(juce::TooltipWindow::backgroundColourId, navy);
        setColour(juce::TooltipWindow::textColourId, screenText(juce::Colours::white, navy));
        setColour(juce::TooltipWindow::outlineColourId, accent);
    }
    juce::Font getPopupMenuFont() override { return textFont(face, menuTextPx); }
    bool shouldPopupMenuScaleWithTargetComponent(const juce::PopupMenu::Options&) override { return false; }
    void preparePopupMenuWindow(juce::Component& c) override { vfd::HostKeys::allowFocus(c); }
    juce::Rectangle<int> getTooltipBounds(const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent) override {
        auto l = tooltipLayout(text);
        return juce::Rectangle<int>(pos.x + 12, pos.y + 18, int(std::ceil(l.getWidth())) + 20, int(std::ceil(l.getHeight())) + 16).constrainedWithin(parent);
    }
    void drawTooltip(juce::Graphics& g, const juce::String& text, int width, int height) override {
        g.fillAll(navy); g.setColour(findColour(juce::TooltipWindow::outlineColourId)); g.drawRect(0,0,width,height);
        tooltipLayout(text).draw(g,juce::Rectangle<float>(10,8,float(width-20),float(height-16)));
    }
private:
    juce::TextLayout tooltipLayout(const juce::String& text) const {
        juce::AttributedString s; s.append(text, textFont(face,tooltipTextPx), findColour(juce::TooltipWindow::textColourId));
        juce::TextLayout l; l.createLayout(s,tooltipWrapPx); return l;
    }
    juce::Colour navy; juce::Typeface::Ptr face;
};
class Tooltips : public juce::TooltipWindow {
public:
    explicit Tooltips(MenuLookAndFeel& look) : TooltipWindow(nullptr,tooltipDelayMs) { setLookAndFeel(&look); }
    ~Tooltips() override { setLookAndFeel(nullptr); }
    // JUCE supplies the visible-tip immediate switch and 500 ms warm-up natively.
};
inline juce::PopupMenu::Options menuOptions(juce::Component& target) { return juce::PopupMenu::Options().withTargetComponent(&target); }
inline void openMenuOnPress(juce::Button& button) { button.setTriggeredOnMouseDown(true); button.setWantsKeyboardFocus(false); }
inline bool sizeFits(juce::Point<int> baseEditorSize, float scale, juce::Rectangle<int> displayUserArea) {
    return baseEditorSize.x * scale <= displayUserArea.getWidth()-24 && baseEditorSize.y * scale <= displayUserArea.getHeight()-24;
}
// Use returned percentages as command IDs; do not change a saved requested zoom
// until the user selects an enabled entry. 0 means even 90% cannot fit.
inline int largestFittingSize(juce::Point<int> base, juce::Rectangle<int> workArea) {
    int fit=0; for(int percent:{90,100,125,150}) if(sizeFits(base,percent/100.0f,workArea))fit=percent; return fit;
}
inline void addSizeMenuItems(juce::PopupMenu& menu, juce::Point<int> base, juce::Rectangle<int> workArea, int currentPercent) {
    for(int percent:{90,100,125,150})menu.addItem(percent,juce::String(percent)+"%",sizeFits(base,percent/100.0f,workArea),percent==currentPercent);
    const int fit=largestFittingSize(base,workArea);
    menu.addItem(1000,"Fit to screen",fit>0); // on command 1000, use largestFittingSize()
}
inline juce::String presetTooltip(const juce::String& fullName, const juce::String& folder) { return folder+"\n"+fullName; }
inline void configureSlider(juce::Slider& slider) { slider.setScrollWheelEnabled(false); slider.setWantsKeyboardFocus(false); }

// Replace only the manual gesture implementation; keep ranges, skew, attachments,
// text conversion, double-click default and parameter IDs exactly as they were.
class FineSlider : public juce::Slider {
public:
    FineSlider() { configureSlider(*this); }
    void mouseDown(const juce::MouseEvent& e) override {
        if (!isEnabled() || e.mods.isPopupMenu()) return;
        axisHorizontal = getSliderStyle()==juce::Slider::LinearHorizontal || getSliderStyle()==juce::Slider::RotaryHorizontalDrag;
        drag.begin(position(e),valueToProportionOfLength(getValue()));
        gesture=std::make_unique<juce::Slider::ScopedDragNotification>(*this);
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if(gesture) setValue(proportionOfLengthToValue(drag.drag(position(e),e.mods.isShiftDown(),pixelsForFullRange)),juce::sendNotificationSync);
    }
    void mouseUp(const juce::MouseEvent&) override { gesture.reset(); }
    void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&) override {} // no accidental wheel edits
    double pixelsForFullRange=250.0; // in this component's coordinates (convert from editor px for art-space controls)
private:
    double position(const juce::MouseEvent& e) const { return axisHorizontal?e.position.x:-e.position.y; }
    bool axisHorizontal=false;
    FineDrag drag;
    std::unique_ptr<juce::Slider::ScopedDragNotification> gesture;
};

inline void revealPresetFolder(const juce::File& folder)
{
    const auto result = showPresetFolder(folder, [](const juce::File& f) { return f.startAsProcess(); });
    if (result.failed()) juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Presets folder",result.getErrorMessage());
}

// Own this inside your existing native save dialog. Keep it alive on failure;
// close the containing window only from onSaved or onCancel. Folder/path rules
// belong in backend, so existing serialization and file locations stay unchanged.
class PresetSavePanel : public juce::Component {
public:
    PresetSavePanel(SaveBackend files, juce::String initialName, juce::Typeface::Ptr face = {}) : ownLook(std::make_shared<MenuLookAndFeel>(juce::Colour(0xff10152b),juce::Colour(0xffc3ff62),face)), backend(std::move(files)) {
        setLookAndFeel(ownLook.get());
        name.setColour(juce::TextEditor::backgroundColourId,juce::Colour(0xff20263c));
        name.setColour(juce::TextEditor::textColourId,juce::Colours::white);
        name.setText(initialName,false); name.setTitle("Preset name"); name.setFont(textFont(face,14));
        name.setWantsKeyboardFocus(true); HostKeys::allowFocus(name);
        error.setFont(textFont(face,14)); error.setMinimumHorizontalScale(1); error.setColour(juce::Label::textColourId,juce::Colours::white);
        error.setJustificationType(juce::Justification::topLeft); error.setTooltip({});
        save.setButtonText("Save"); cancel.setButtonText("Cancel");
        for (juce::Component* c : std::array<juce::Component*,4>{ &name, &error, &save, &cancel }) addAndMakeVisible(c);
        save.setWantsKeyboardFocus(false);cancel.setWantsKeyboardFocus(false);
        save.onClick = [this] { submit(); }; name.onReturnKey = [this] { submit(); };
        cancel.onClick = [this] { flow.cancel(); if(onCancel)onCancel(); }; name.onEscapeKey = cancel.onClick;
        name.onTextChange = [this] { error.setText({},juce::dontSendNotification); };
        setSize(440,160);
    }
    // Optional existing USER subfolder field; retain it across errors/collisions.
    void setFolderField(const juce::String& initialFolder, std::function<SaveBackend(const juce::String&)> factory) {
        backendForFolder=std::move(factory);folder.setText(initialFolder,false);folder.setTitle("Preset folder");
        folder.setFont(name.getFont());folder.setColour(juce::TextEditor::backgroundColourId,juce::Colour(0xff20263c));
        folder.setColour(juce::TextEditor::textColourId,juce::Colours::white);HostKeys::allowFocus(folder);
        folder.onReturnKey=[this] { submit(); };folder.onEscapeKey=cancel.onClick;
        addAndMakeVisible(folder);setSize(getWidth(),200);resized();
    }
    juce::TextEditor& folderEditor() noexcept { return folder; }
    ~PresetSavePanel() override { setLookAndFeel(nullptr); }
    void resized() override {
        name.setBounds(12,12,getWidth()-24,30);
        if(folder.isVisible())folder.setBounds(12,46,getWidth()-24,30);
        error.setBounds(12,folder.isVisible()?80:46,getWidth()-24,64);
        save.setBounds(getWidth()-180,getHeight()-38,78,27);cancel.setBounds(getWidth()-92,getHeight()-38,80,27);
    }
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xff10152b)); }
    void submit() {
        if (flow.stage == SaveStage::collision) return;
        if (backendForFolder) backend=backendForFolder(folder.getText());
        flow.name = name.getText().toStdString(); flow.submit(backend);
        if (flow.stage != SaveStage::collision) { refresh(); return; }
        refresh();
        juce::PopupMenu m;m.addItem(1,"Replace");m.addItem(2,"Save a copy");m.addItem(3,"Cancel");
        juce::Component::SafePointer<PresetSavePanel> safe(this);
        m.setLookAndFeel(ownLook.get());
        m.showMenuAsync(menuOptions(save).withInitiallySelectedItem(2),[safe, keepLookAlive=ownLook](int result) {
            if (!safe) return;
            safe->flow.choose(result==1?CollisionChoice::replace:result==2?CollisionChoice::copy:CollisionChoice::cancel,safe->backend);
            safe->refresh();
        });
    }
    const SaveFlow& state() const noexcept { return flow; }
    juce::TextEditor& nameEditor() noexcept { return name; }
    std::function<void(const juce::String&)> onSaved;
    std::function<void()> onCancel;
private:
    void refresh() {
        name.setEnabled(flow.stage != SaveStage::collision); folder.setEnabled(flow.stage != SaveStage::collision);save.setEnabled(flow.stage != SaveStage::collision);
        error.setText(juce::String::fromUTF8(flow.reason.c_str()),juce::dontSendNotification); error.setTooltip(error.getText());
        if (flow.stage == SaveStage::saved && !completionDelivered) {
            completionDelivered=true;
            if(onSaved)onSaved(juce::String::fromUTF8(flow.savedName.c_str()));
        }
    }
    std::shared_ptr<MenuLookAndFeel> ownLook;
    bool completionDelivered=false;
    SaveBackend backend; SaveFlow flow; juce::TextEditor name,folder;
    std::function<SaveBackend(const juce::String&)> backendForFolder; juce::Label error; juce::TextButton save,cancel;
};
// Native, free-floating name dialog. The editor must outlive the backend closures;
// capture its SafePointer in those closures when the editor can close mid-save.
inline juce::Component::SafePointer<juce::DialogWindow> showPresetSave(SaveBackend backend, const juce::String& initialName,
    std::function<void(const juce::String&)> saved, juce::Typeface::Ptr face = {})
{
    auto panel=std::make_unique<PresetSavePanel>(std::move(backend),initialName,std::move(face));
    auto* body=panel.get();
    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle="Save preset"; options.dialogBackgroundColour=juce::Colour(0xff10152b);
    options.useNativeTitleBar=true; options.resizable=false; options.escapeKeyTriggersCloseButton=true;
    options.content.setOwned(panel.release());
    juce::Component::SafePointer<juce::DialogWindow> window(options.launchAsync());
    body->onCancel=[window] { if(window)window->exitModalState(0); };
    body->onSaved=[window,saved=std::move(saved)](const juce::String& name) { if(window)window->exitModalState(1);if(saved)saved(name); };
    return window;
}

} // namespace vfd::ui
