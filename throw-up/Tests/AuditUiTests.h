#pragma once
// Included after HostTests helpers, inside its anonymous namespace. Claude only.
// All interaction uses JUCE component calls/key dispatch. No global pointer motion.
void runAuditUiTests(const juce::File& shots, bool native)
{
    ThrowUpProcessor p;
    ThrowUpEditor editor(p);
    auto* preset=dynamic_cast<juce::ComboBox*>(findNamed(editor,"Factory presets"));
    check(preset!=nullptr,"audit finds native preset opener");
    check(editor.choiceTextForTesting("releaseSync",0)=="Off"&&editor.choiceTextForTesting("predelaySync",0)=="Off","both sync zero values display Off");
    check(editor.choiceTextForTesting("releaseSync",2)=="1/8","note choice stored ordering preserved");
    for(float zoom:{.8f,.9f,1.f,1.25f,1.5f}) {
        editor.applyScale(zoom);
        const auto tag=juce::String(juce::roundToInt(zoom*100));
        check(std::abs(preset->getLookAndFeel().getComboBoxFont(*preset).getHeight()-preset->getHeight()*.68f)<.01f,
              "preset keeps original large italic type");
        check(findNamed(editor,"Page ROOM")->getBottom()<=preset->getY(),"page tabs stay above the preset name");
        check(dynamic_cast<juce::Button*>(findNamed(editor,"SAFE"))->getButtonText()=="SAFE"
              &&dynamic_cast<juce::Button*>(findNamed(editor,"SEND"))->getButtonText()=="SEND",
              "bottom keys retain original single-line names");
        for(int page=0;page<4;++page) {
            editor.showPage(static_cast<ThrowUpEditor::Page>(page));
            std::vector<juce::Component*> hit;
            for(auto* c:editor.getChildren())if(c->isVisible()) {
                if(auto* button=dynamic_cast<juce::Button*>(c)) {
                    check(button->getWidth()>=juce::roundToInt(27*zoom)&&button->getHeight()>=juce::roundToInt(27*zoom),"every visible key has suite target dimensions");
                    check(!button->getWantsKeyboardFocus(),"keys leave keyboard with host");hit.push_back(c);
                } else if(dynamic_cast<juce::Slider*>(c)||dynamic_cast<juce::ComboBox*>(c)) hit.push_back(c);
                if(auto* value=dynamic_cast<juce::Label*>(c); value && value->getName().endsWith(" value")) {
                    const auto name = value->getName();
                    const float artHeight = name == "THROW value" ? 43.0f
                        : name == "SIZE value" || name == "DECAY value" || name == "PRE-DELAY value" || name == "DIFFUSION value" ? 29.0f : 25.0f;
                    check(std::abs(value->getFont().getHeight()-artHeight*editor.getWidth()/1030.0f)<.01f
                          && value->getFont().getTypefaceName().contains("Chakra Petch")
                          && juce::exactlyEqual(value->getMinimumHorizontalScale(),1.f),
                          "values use original Chakra Petch sizes without squeezing");
                }
            }
            for(size_t i=0;i<hit.size();++i)for(size_t j=i+1;j<hit.size();++j)
                check(!hit[i]->getBounds().intersects(hit[j]->getBounds()),"visible sibling action targets are disjoint");
            saveImage(editor,shots.getChildFile("page-"+juce::String(page)+"-"+tag+".png"));
        }
        auto* info=dynamic_cast<juce::Button*>(findNamed(editor,"INFO"));
        check(std::abs(info->getBounds().getCentreX()-editor.getWidth()/2)<=2,"INFO stays on shell centre line");
        info->onClick();
        auto* overlay=dynamic_cast<vfd::InfoOverlay*>(findNamed(editor,"VFD Info Page"));
        check(overlay&&overlay->getParentComponent()==&editor,"INFO is outside shell transforms");
        overlay->scrollViewport().setViewPosition(0,0);
        saveImage(editor,shots.getChildFile("info-top-"+tag+".png"),false);
        overlay->scrollViewport().setViewPosition(0,10000);
        saveImage(editor,shots.getChildFile("info-footer-"+tag+".png"),false);
        overlay->dismiss();
    }
    editor.applyScale(1);
    editor.showPage(ThrowUpEditor::Page::trigger);
    auto* release=dynamic_cast<juce::Label*>(findNamed(editor,"RELEASE value"));
    release->setText("1.2 s",juce::sendNotificationSync);
    check(std::abs(get(p,"throwRelease")-1200)<.01f,"real release value handler converts seconds");
    auto* knob=dynamic_cast<juce::Slider*>(findNamed(editor,"THROW"));
    set(p,"mix",40);
    const auto point=knob->getLocalBounds().getCentre().toFloat();
    const auto dragEvent=[&](float y,bool shift) {
        auto e=mouseEvent(*knob,1);
        return juce::MouseEvent(e.source,{point.x,point.y+y},juce::ModifierKeys::leftButtonModifier|(shift?juce::ModifierKeys::shiftModifier:0),1,0,0,0,0,knob,knob,e.eventTime,point,e.mouseDownTime,1,true);
    };
    throwup::tests::PresetHostObserver observer(p);observer.clear();
    knob->mouseDown(dragEvent(0,false));knob->mouseDrag(dragEvent(-36,false));const double normal=knob->getValue();
    knob->mouseDrag(dragEvent(-36,true));check(std::abs(knob->getValue()-normal)<.001,"Shift down at stationary pointer keeps value");
    knob->mouseDrag(dragEvent(-72,true));check(std::abs(knob->getValue()-normal-1)<.02,"THROW Shift uses tenth sensitivity");
    const auto fine=knob->getValue();knob->mouseDrag(dragEvent(-72,false));check(std::abs(knob->getValue()-fine)<.001,"Shift release keeps value");
    knob->mouseUp(dragEvent(-72,false));
    check(observer.begins[0]==1&&observer.ends[0]==1,"fine drag stays one host gesture");
    juce::MouseWheelDetails wheel;wheel.deltaX=.2f;wheel.deltaY=.3f;
    knob->mouseWheelMove(dragEvent(0,false),wheel);check(juce::exactlyEqual(knob->getValue(),fine),"wheel cannot change THROW");
    auto* held=dynamic_cast<juce::Button*>(findNamed(editor,"Page THROW"));
    held->setState(juce::Button::buttonNormal);const auto up=held->createComponentSnapshot(held->getLocalBounds());
    held->setState(juce::Button::buttonDown);const auto down=held->createComponentSnapshot(held->getLocalBounds());
    int changed=0;for(int y=0;y<up.getHeight();++y)for(int x=0;x<up.getWidth();++x)if(up.getPixelAt(x,y)!=down.getPixelAt(x,y))++changed;
    check(changed>0,"held tab immediately darkens");saveImage(*held,shots.getChildFile("tab-held.png"),false);held->setState(juce::Button::buttonNormal);
    editor.pollForTesting();const auto repaints=editor.repaintCountForTesting();
    for(int i=0;i<50;++i)editor.pollForTesting();
    check(editor.repaintCountForTesting()==repaints,"settled polls issue no screen repaint requests");
    const auto file=p.saveUserPreset("Rooms","User baseline");p.loadUserPreset(file);editor.pollForTesting();
    set(p,"grit",63.2f);editor.pollForTesting();check(preset->getText().endsWith(" *"),"user edit shows star");
    set(p,"mix",70);editor.pollForTesting();check(preset->getText().endsWith(" *"),"performance control leaves room edit marker intact");
    const auto broken=ThrowUpProcessor::userPresetRoot().getChildFile("Broken.throwup");broken.replaceWithText("bad preset");
    editor.rebuildPresetMenu();std::function<void()> brokenAction;
    for(juce::PopupMenu::MenuItemIterator it(*preset->getRootMenu(),true);it.next();)if(it.getItem().text=="Broken")brokenAction=it.getItem().action;
    check(bool(brokenAction),"corrupt USER item is reachable");
    const auto before=p.apvts.copyState();brokenAction();editor.pollForTesting();
    auto* status=dynamic_cast<juce::Label*>(findNamed(editor,"Preset status"));
    check(status->getText().startsWith("Couldn't load Broken")&&status->getTooltip().contains(broken.getFullPathName()),"broken preset explains failure with path tooltip");
    check(p.apvts.copyState().isEquivalentTo(before),"failed selection preserves all audio parameters");
    saveImage(editor,shots.getChildFile("load-error.png"));
    check(pumpTimersUntil([&]{return status->getText().isEmpty();},3500),"load failure expires after three seconds");
    if(!native)return;

    // Native top-level menus are exercised with key dispatch, never CGEvent/real mouse moves.
    juce::Component holder;holder.setSize(editor.getWidth(),editor.getHeight());holder.addAndMakeVisible(editor);
    holder.setTopLeftPosition(-6000,-6000);holder.addToDesktop(juce::ComponentPeer::windowIsTemporary);holder.setVisible(true);
    const std::array<const char*,7> ids{"trigger","releaseSync","predelaySync","predelayFeel","swell","shimmerPitch","duckSource"};
    const std::array<const char*,7> names{"MODE choices","SYNC choices","PRE SYNC choices","FEEL choices","SWELL choices","PITCH choices","DUCK FROM choices"};
    for(size_t i=0;i<ids.size();++i) {
        editor.showPage(i<2?ThrowUpEditor::Page::trigger:i<6?ThrowUpEditor::Page::space:ThrowUpEditor::Page::mix);
        set(p,ids[i],0);auto* opener=dynamic_cast<juce::Button*>(findNamed(editor,names[i]));
        check(opener&&opener->getTriggeredOnMouseDown(),"choice opens on press");
        opener->onClick();
        // The opener queues menu creation. Queue inspection directly behind it:
        // no timer/message-loop wait between opening, asserting and selecting.
        // JUCE's popup timer dismisses a CLI run's non-frontmost menu otherwise.
        bool inspected=false;
        juce::MessageManager::callAsync([&] {
            juce::Component::SafePointer<juce::Component> menu(juce::Component::getCurrentlyModalComponent());
            check(menu&&menu->getParentComponent()==nullptr&&menu->isOnDesktop(),"choice menu floats outside editor");
            check(std::abs(opener->getLookAndFeel().getPopupMenuFont().getHeight()-17)<.01f,"menu keeps BEFORE Chakra Petch at fixed 17 px");
            menu->keyPressed(juce::KeyPress(juce::KeyPress::downKey));menu->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
            inspected=true;
        });
        for(int attempts=0;attempts<50&&!inspected;++attempts)juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
        check(inspected,"queued native choice inspection completes");
        juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
        check(juce::exactlyEqual(get(p,ids[i]),1.f),"native choice selection keeps stored index mapping");
    }
    const auto blocked=ThrowUpProcessor::userPresetRoot().getChildFile("Blocked");blocked.replaceWithText("file");
    p.saveUserPreset("Rooms","Duplicate");editor.openSaveDialog();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    auto* dialog=dynamic_cast<juce::DialogWindow*>(juce::Component::getCurrentlyModalComponent());
    check(dialog!=nullptr,"SAVE opens one native dialog");
    auto* panel=dynamic_cast<vfd::ui::PresetSavePanel*>(dialog->getContentComponent());
    check(panel!=nullptr,"SAVE embeds shared verified panel");
    panel->nameEditor().setText("Duplicate");panel->folderEditor().setText("Blocked");panel->submit();
    check(panel->state().nameBoxOpen()&&!panel->state().reason.empty()&&panel->nameEditor().getText()=="Duplicate"&&panel->folderEditor().getText()=="Blocked","failure keeps both editable fields");
    saveImage(*panel,shots.getChildFile("save-failure.png"),false);
    panel->folderEditor().setText("Rooms");panel->submit();
    juce::Component::SafePointer<juce::Component> collision(juce::Component::getCurrentlyModalComponent());
    check(collision&&collision!=dialog&&collision->getParentComponent()==nullptr&&collision->isOnDesktop(),"collision opens stock native menu");
    collision->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));juce::MessageManager::getInstance()->runDispatchLoopUntil(150);
    check(ThrowUpProcessor::userPresetFile("Rooms","Duplicate 2").existsAsFile()&&p.getUserPresetName()=="Duplicate 2","Return selects copy and commits actual identity after verification");
    holder.removeFromDesktop();holder.removeChildComponent(&editor);
}
