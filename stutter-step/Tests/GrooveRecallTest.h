#pragma once
#include "StutterProcessor.h"
#include <cstdio>

namespace grooveRecallTest {
struct Snapshot {
    juce::String name, user, folder, values;
    int factory = -1;
    bool edited = false;
    juce::MemoryBlock parameters, bytes;
};

inline Snapshot capture (StutterProcessor& processor)
{
    const auto info = processor.getGrooveInfo();
    Snapshot result;
    result.name = info.name;
    result.user = info.user;
    result.factory = info.presetIndex;
    result.edited = info.edited;
    result.folder = info.user.isNotEmpty() ? processor.userGrooveFileFor (info.user).getParentDirectory().getFullPathName()
        : info.presetIndex >= 0 ? juce::String (stutter::factoryGroove (info.presetIndex).folder) : "NEW";
    juce::MemoryOutputStream parameters;
    for (auto* parameter : processor.getParameters()) {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter);
        const auto raw = processor.apvts.getRawParameterValue (ranged->paramID)->load();
        parameters.writeFloat (parameter->getValue());
        parameters.writeFloat (raw);
        char numbers[96];
        std::snprintf (numbers, sizeof (numbers), "=%.9g (raw %.9g); ", parameter->getValue(), raw);
        result.values += ranged->paramID;
        result.values += juce::String (numbers);
    }
    result.parameters = parameters.getMemoryBlock();
    result.bytes = processor.userGrooveBytes();
    return result;
}

inline bool matches (const Snapshot& expected, const Snapshot& actual, const juce::String& context)
{
    const bool same = expected.name == actual.name && expected.user == actual.user && expected.folder == actual.folder
        && expected.factory == actual.factory && expected.edited == actual.edited
        && expected.parameters == actual.parameters && expected.bytes == actual.bytes;
    if (! same) {
        std::printf ("Groove mismatch: %s (parameter bytes %s, groove bytes %s)\n", context.toRawUTF8(),
                     expected.parameters == actual.parameters ? "identical" : "different",
                     expected.bytes == actual.bytes ? "identical" : "different");
        const auto print = [] (const char* label, const Snapshot& s) {
            std::printf ("  %s name='%s' USER='%s' folder='%s' factory=%d edited=%d\n    values: %s\n",
                         label, s.name.toRawUTF8(), s.user.toRawUTF8(), s.folder.toRawUTF8(), s.factory, s.edited, s.values.toRawUTF8());
        };
        print ("expected", expected);
        print ("actual  ", actual);
    }
    return same;
}
}
