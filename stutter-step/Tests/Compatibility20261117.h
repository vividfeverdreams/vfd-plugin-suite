#pragma once
// Captured against the unchanged 0.5.1 processor before the 2026-11-17 UI work.
// Only the console runner includes this file. No GUI runtime or audio device is opened.
namespace auditCompat {
static juce::MemoryBlock parameters (StutterProcessor& p)
{
    juce::MemoryOutputStream out;
    for (auto* parameter : p.getParameters()) out.writeFloat (parameter->getValue());
    return out.getMemoryBlock();
}
static int run (const juce::File& folder, bool capture)
{
    if (capture && folder.getChildFile ("manifest.tsv").exists()) return 2; // never replace the baseline
    if (capture && folder.createDirectory().failed()) return 2;
    juce::String manifest;
    int count = 0, bad = 0;
    const auto add = [&] (StutterProcessor& source, const juce::String& label) {
        const auto stem = juce::String (++count).paddedLeft ('0', 3);
        juce::MemoryBlock state;
        source.getStateInformation (state);
        StutterProcessor fresh;
        fresh.setStateInformation (state.getData(), (int) state.getSize());
        const compat::Run spec { count % 3 == 0 ? 90.0 : count % 3 == 1 ? 140.0 : 174.0, count * 7919, count % 5 != 0 };
        const auto hash = compat::renderHash (fresh, spec);
        bad += ! folder.getChildFile (stem + ".state").replaceWithData (state.getData(), state.getSize());
        const auto values = parameters (fresh);
        bad += ! folder.getChildFile (stem + ".params").replaceWithData (values.getData(), values.getSize());
        manifest << stem << "\t" << label << "\t" << juce::String (spec.bpm) << "\t" << juce::String (spec.start)
                 << "\t" << (spec.playing ? "1" : "0") << "\t" << hash << "\n";
    };
    if (capture) {
        for (int i = 0; i < numFactoryGrooves; ++i) { StutterProcessor p; p.loadFactory (i); add (p, "factory " + juce::String (factoryGroove (i).name)); }
        juce::Random::getSystemRandom().setSeed (20261117);
        for (int i = 0; i < 20; ++i) { StutterProcessor p; p.rollFrom = i % (int) Family::count; p.rollNewGroove(); add (p, "random " + juce::String (i)); }
        StutterProcessor p;
        for (auto* param : p.getParameters()) {
            const float value = param->getDefaultValue() > 0.5f ? 0.0f : 1.0f;
            param->setValueNotifyingHost (value);
        }
        auto pattern = p.getPattern(); pattern[2] = { Step::ghost, true, 7 }; p.setPattern (pattern);
        add (p, "every parameter off default");
        bad += ! folder.getChildFile ("manifest.tsv").replaceWithText (manifest);
    } else {
        const auto lines = juce::StringArray::fromLines (folder.getChildFile ("manifest.tsv").loadFileAsString());
        for (const auto& line : lines) {
            if (line.isEmpty()) continue;
            const auto fields = juce::StringArray::fromTokens (line, "\t", "");
            if (fields.size() != 6) { ++bad; continue; }
            ++count;
            juce::MemoryBlock state, expected;
            if (! folder.getChildFile (fields[0] + ".state").loadFileAsData (state)
                || ! folder.getChildFile (fields[0] + ".params").loadFileAsData (expected)) { ++bad; continue; }
            StutterProcessor p;
            p.setStateInformation (state.getData(), (int) state.getSize());
            const bool sameParams = parameters (p) == expected;
            const bool sameAudio = compat::renderHash (p, { fields[2].getDoubleValue(), fields[3].getLargeIntValue(), fields[4] == "1" }) == fields[5];
            if (! sameParams || ! sameAudio) { ++bad; std::printf ("Compatibility mismatch: %s (parameters %d audio %d)\n", fields[1].toRawUTF8(), sameParams, sameAudio); }
        }
        if (count < 96) ++bad;
    }
    std::printf ("2026-11-17 compatibility: %d states, %d parameter comparisons, %d offline renders, %d failures (%s)\n", count, count, count, bad, capture ? "captured" : "verified");
    return bad == 0 ? 0 : 1;
}
}
