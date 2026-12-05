// Included inside UpdateTests.cpp's anonymous namespace. Claude runs --ui-kit outside sandbox.
// All actions use JUCE component methods; never move the system mouse pointer.
void testUiKit(const juce::File& shots)
{
    using namespace vfd::ui;
    juce::MemoryBlock fontData,logo;
    juce::File(VFD_FONT_FILE).loadFileAsData(fontData);juce::File(VFD_LOGO_FILE).loadFileAsData(logo);
    const auto face=juce::Typeface::createSystemTypefaceFor(fontData.getData(),fontData.getSize());
    const auto theme=vfd::themeFor("YOI-BOI");
    MenuLookAndFeel look(theme.panel,theme.accent,face);
    check(std::abs(look.getPopupMenuFont().getHeight()-16)<.01f,"kit: menu stays 16 px");
    check(!look.shouldPopupMenuScaleWithTargetComponent({}),"kit: menus ignore target zoom");
    SmallKey key("SMALL",[](juce::Graphics& g,juce::Rectangle<float> b,bool,bool){g.setColour(juce::Colours::antiquewhite);g.fillRoundedRectangle(b,3);});
    for(float scale:{.9f,1.f,1.5f}){
        const auto n=juce::roundToInt(27*scale);
        const auto art=juce::Rectangle<int>(100,100,12,12);
        check(key.setSeat(art,juce::Rectangle<int>(80,80,60,60),scale),"kit: expanded key fits free cell");
        check(key.getWidth()>=n&&key.getHeight()>=n&&key.artBounds().translated(float(key.getX()),float(key.getY())).toNearestInt()==art,"kit: art fixed, hit target grows");
        check(!key.setSeat(art,art,scale),"kit: overlapping allocation rejected");
        const auto row=presetRow({0,0,450,100},scale);
        check(row.fits&&row.name.getRight()<=row.dropdown.getX()&&row.dropdown.getRight()<=row.shuffle.getX()&&row.shuffle.getRight()<row.previous.getX()&&row.next.getRight()<row.save.getX(),"kit: preset row ordered without overlap");
        vfd::InfoOverlay page("YOI-BOI",theme,static_cast<const char*>(logo.getData()),logo.getSize(),face);
        page.setEditorBounds({0,0,juce::roundToInt(550*scale),juce::roundToInt(736*scale)},{550,736});page.open(nullptr);
        auto& viewport=page.scrollViewport();
        auto* content=viewport.getViewedComponent();
        check(content->getTransform().isIdentity()&&content->getWidth()==480&&content->getHeight()==708,
              "kit: INFO keeps its BEFORE composition inside the scaled viewport");
        check(std::abs(viewport.getTransform().mat00-scale)<.001f&&std::abs(viewport.getTransform().mat11-scale)<.001f,
              "kit: INFO viewport, type and hit targets follow editor zoom");
        const auto labels=[&](auto&& self,juce::Component& c)->bool{
            if(auto* label=dynamic_cast<juce::Label*>(&c)){
                const auto name=label->getName();
                const bool heading=name.startsWith("ABOUT ")||name=="EXECUTIVE PRODUCERS"||name=="SUPPORT THE WORK";
                if(std::abs(label->getFont().getHeight()-(heading?11.f:name=="Vivid Fever Dreams"?26.f:14.f))>.01f)return false;
                if(std::abs(label->getFont().getExtraKerningFactor()-(heading?.13f:0.f))>.001f)return false;
            }
            for(auto* child:c.getChildren())if(!self(self,*child))return false;return true;};
        check(labels(labels,*content),"kit: INFO retains BEFORE font heights and tracking without a size floor");
        viewport.setViewPosition(0,0);
        if(shots!=juce::File())save(render(page),shots.getChildFile("kit-info-top-"+juce::String(int(scale*100))+".png"));
        viewport.setViewPosition(0,10000);
        check(viewport.getViewPositionY()>0 || viewport.getHeight()>=708,"kit: INFO footer reachable by scroll or full-height viewport");
        if(shots!=juce::File())save(render(page),shots.getChildFile("kit-info-footer-"+juce::String(int(scale*100))+".png"));
        page.setEditorBounds({0,0,juce::roundToInt(550*scale),juce::roundToInt(400*scale)},{550,736});
        viewport.setViewPosition(0,10000);
        check(viewport.getViewPositionY()>0&&viewport.getMaximumVisibleWidth()>=480,
              "kit: short host window scrolls the footer without narrowing the BEFORE text measure");
    }
    key.setState(juce::Button::buttonNormal);const auto up=render(key);key.setState(juce::Button::buttonDown);const auto down=render(key);
    auto centre=key.artBounds().getCentre()*2.f;
    check(down.getPixelAt(int(centre.x),int(centre.y)).getBrightness()<up.getPixelAt(int(centre.x),int(centre.y)).getBrightness(),"kit: held key darkens immediately");
    if(shots!=juce::File()){save(up,shots.getChildFile("kit-key-up.png"));save(down,shots.getChildFile("kit-key-held.png"));}
    const auto numeric=numberFont(face,11);
    const auto ownFont=juce::Font(juce::FontOptions(face).withHeight(11));
    check(numeric.getTypefacePtr()==face&&std::abs(numeric.getHeight()-11)<.01f,
          "kit: live digits retain the supplied plug-in face and requested height");
    for(const auto* digits:{"111","888","-24.7"})
        check(std::abs(juce::GlyphArrangement::getStringWidth(numeric,digits)-juce::GlyphArrangement::getStringWidth(ownFont,digits))<.01f,
              "kit: live digits retain the plug-in font's natural advances");
    auto navy=juce::Colour(0xff10152b),text=screenText(juce::Colours::grey,navy);
    check(text.getRed()>=191&&text.getGreen()>=191&&text.getBlue()>=191&&text.isOpaque(),"kit: minimum opaque screen text");
    juce::Image tooltip(juce::Image::ARGB,380,140,true);{juce::Graphics g(tooltip);look.drawTooltip(g,"A readable tooltip with a long folder path and a plain recovery reason. The whole message wraps at 360 px.",380,140);}
    if(shots!=juce::File())save(tooltip,shots.getChildFile("kit-tooltip.png"));
    vfd::InfoButton info(theme,face);info.setBounds(infoKeyBounds({0,0,200,40}));
    check(info.getWidth()==72&&info.getHeight()==27&&!info.getWantsKeyboardFocus(),"kit: standard centered INFO target");
    if(shots!=juce::File())save(render(info),shots.getChildFile("kit-info-key.png"));
    SaveBackend failBackend{[](const std::string&){return false;},[](const std::string&,bool)->WriteResult{return {false,"Couldn't write in this folder. Check its permissions and try again."};}};
    PresetSavePanel panel(failBackend,"Keep my typing",face);panel.setFolderField("Bass/Deep",[failBackend](const juce::String&){return failBackend;});panel.setLookAndFeel(&look);panel.submit();
    check(panel.state().nameBoxOpen()&&panel.nameEditor().getText()=="Keep my typing"&&panel.folderEditor().getText()=="Bass/Deep"&&!panel.state().reason.empty(),"kit: failed save retains editable name and reason");
    if(shots!=juce::File())save(render(panel),shots.getChildFile("kit-save-failed.png"));
    panel.setLookAndFeel(nullptr);
    int completions=0;
    SaveBackend successful{[](const std::string&){return false;},[](const std::string&,bool)->WriteResult{return {true,{}};}};
    PresetSavePanel saved(successful,"Once");saved.onSaved=[&](const juce::String&){++completions;};saved.submit();saved.submit();
    check(completions==1,"kit: save completion delivered once");
    check(sizeFits({550,736},1,{0,0,1000,800})&&!sizeFits({550,736},1.5f,{0,0,1000,800}),"kit: oversize window choices disabled");
}

void testUiKitNative(const juce::File& shots)
{
    using namespace vfd::ui;
    MenuLookAndFeel look(juce::Colour(0xff10152b),juce::Colour(0xffc3ff62));
    std::string written;bool replaceUsed=true;
    SaveBackend backend{[](const std::string& n){return n=="Same";},[&](const std::string& n,bool replace)->WriteResult{written=n;replaceUsed=replace;return {true,{}};}};
    PresetSavePanel panel(backend,"Same");panel.setLookAndFeel(&look);
    juce::DocumentWindow window("VFD UI kit test",juce::Colour(0xff10152b),juce::DocumentWindow::closeButton);
    window.setUsingNativeTitleBar(true);window.setContentNonOwned(&panel,true);window.centreWithSize(440,160);window.setVisible(true);
    panel.submit();
    // JUCE dismisses popup menus on its timer when the process is not frontmost (a CLI test run),
    // so look for the menu and press Return before pumping the message loop.
    juce::Component::SafePointer<juce::Component> popup(juce::Component::getCurrentlyModalComponent());
    check(popup!=nullptr&&popup->getParentComponent()==nullptr&&popup->isOnDesktop(),"kit native: collision menu floats outside the window");
    if(popup){
        if(shots!=juce::File())save(render(*popup),shots.getChildFile("kit-save-collision-native.png"));
        if(auto* peer=popup->getPeer())peer->handleKeyPress(juce::KeyPress(juce::KeyPress::returnKey));
        for(int i=0;i<8;++i)juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
    }
    check(written=="Same 2"&&!replaceUsed&&panel.state().stage==SaveStage::saved,"kit native: Return chooses Save a copy by default");
    juce::PopupMenu::dismissAllActiveMenus();
    window.setVisible(false);window.clearContentComponent();panel.setLookAndFeel(nullptr);
}
