#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace shifty::tests::nativeMenu {

// A CLI test is not the foreground process. JUCE can dismiss its menus on the next
// menu timer, so inspect immediately, then pump only tiny steps for queued openers.
inline juce::Component::SafePointer<juce::Component> waitForPopup()
{
    const auto deadline = juce::Time::getMillisecondCounterHiRes() + 100.0;
    do {
        if (auto* modal = juce::Component::getCurrentlyModalComponent();
            modal != nullptr && modal->isVisible() && modal->isOnDesktop()
                && modal->getParentComponent() == nullptr)
            return modal;
        juce::MessageManager::getInstance()->runDispatchLoopUntil(1);
    } while (juce::Time::getMillisecondCounterHiRes() < deadline);
    return {};
}

inline void finishClose()
{
    // Modal completion and menu destruction are asynchronous, even after dismissAll.
    for (int i = 0; i < 10; ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil(1);
}

} // namespace shifty::tests::nativeMenu
