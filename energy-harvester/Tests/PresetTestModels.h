#pragma once
#include "EnergyHarvesterProcessor.h"
#include <cstdlib>
#include <iomanip>
#include <optional>
#include <sstream>
#include <stdexcept>

namespace energy::test {
// Install before constructing any processor/editor. Never inspect a real USER
// folder, even when this test is invoked without the HostTests main wrapper.
class ScopedPresetRoot {
public:
    ScopedPresetRoot()
        : root(juce::File::getSpecialLocation(juce::File::tempDirectory)
                   .getChildFile("energy-harvester-host-keys-"+juce::Uuid().toString())) {
        if(const auto* previous=std::getenv("ENERGY_HARVESTER_PRESET_ROOT"))saved=previous;
        if(root.createDirectory().failed())throw std::runtime_error("Cannot create temporary USER root");
        if(setenv("ENERGY_HARVESTER_PRESET_ROOT",root.getFullPathName().toRawUTF8(),1)!=0){
            root.deleteRecursively();throw std::runtime_error("Cannot redirect USER presets to temporary root");
        }
    }
    ~ScopedPresetRoot(){
        if(saved)setenv("ENERGY_HARVESTER_PRESET_ROOT",saved->c_str(),1);
        else unsetenv("ENERGY_HARVESTER_PRESET_ROOT");
        root.deleteRecursively();
    }
    const juce::File root;
private:
    std::optional<std::string> saved;
    JUCE_DECLARE_NON_COPYABLE(ScopedPresetRoot)
};

// Compare an arrow-driven processor against independent, direct preset recalls.
// Use actual APVTS values: a hand-computed single range round trip misses JUCE's
// AudioParameterFloat -> getValue -> APVTS conversion on logarithmic controls.
inline std::string presetRecallDifference(const EnergyHarvesterProcessor& expected,
                                          const EnergyHarvesterProcessor& actual) {
    const auto wanted=expected.presetLabel(),got=actual.presetLabel();
    const auto wantedValues=expected.currentValues(),gotValues=actual.currentValues();
    if(wanted==got&&wantedValues==gotValues)return {};
    std::ostringstream out;
    out<<"expected preset='"<<wanted.first<<" / "<<wanted.second
       <<"'; actual preset='"<<got.first<<" / "<<got.second<<"'"<<std::setprecision(10);
    for(const auto& [id,value]:wantedValues){
        const auto found=gotValues.find(id);
        if(found==gotValues.end())out<<"; "<<id<<" expected="<<value<<" actual=<missing>";
        else if(value!=found->second)out<<"; "<<id<<" expected="<<value<<" actual="<<found->second;
    }
    return out.str();
}
}
