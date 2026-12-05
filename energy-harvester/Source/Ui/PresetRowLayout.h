#pragma once
#include "VfdUiKit.h"
#include "TypeLayout.h"

namespace energy::ui {
inline vfd::ui::PresetRow presetRowLayout(juce::Rectangle<int> plate) {
    constexpr int key=27,gap=3;
    auto row=plate.withHeight(key);
    vfd::ui::PresetRow r;
    r.previous=row.removeFromLeft(key);row.removeFromLeft(gap);
    r.save=row.removeFromRight(40);row.removeFromRight(gap);
    r.shuffle=row.removeFromRight(key);row.removeFromRight(gap);
    r.next=row.removeFromRight(key);row.removeFromRight(gap);
    r.dropdown=row.removeFromRight(key);row.removeFromRight(gap);
    r.name=row;
    r.fits=plate.getHeight()>=key&&r.name.getWidth()>=60;
    return r;
}
}
