// Console/offline only: no GUI initialiser, editor, device, or plug-in loader.
#include "BackScratchProcessor.h"
#include <iostream>
#include <cmath>
#include "AuditConsoleTests.h"

using Processor = backScratch::BackScratchProcessor;
struct AuditHead final : juce::AudioPlayHead {
    double beat = 0;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo p; p.setBpm(123); p.setPpqPosition(beat); p.setIsPlaying(true);
        p.setTimeSignature(TimeSignature{4, 4}); return p;
    }
};
juce::MemoryBlock values(Processor& p) {
    juce::MemoryBlock b;
    for (auto* v : p.getParameters()) { auto x = v->getValue(); b.append(&x, sizeof x); }
    return b;
}
juce::MemoryBlock render(Processor& p) {
    AuditHead head; p.setPlayHead(&head); p.setNonRealtime(true);
    p.setPlayConfigDetails(2, 2, 48000, 256); p.prepareToPlay(48000, 256);
    juce::AudioBuffer<float> audio(2, 256); juce::MidiBuffer midi; juce::MemoryBlock result;
    for (int block = 0; block < 512; ++block) {
        head.beat = block * 256 * 123.0 / (60 * 48000);
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 256; ++i) {
            const auto t = block * 256 + i;
            audio.setSample(ch, i, float(.19 * std::sin(t * (.019 + ch * .003))
                + .07 * std::sin(t * .127) + (t % 12000 < 12 ? .3 : 0)));
        }
        // Exercise both host bypass and normal paths without an audio device.
        if (block >= 384 && block < 400) p.processBlockBypassed(audio, midi);
        else p.processBlock(audio, midi);
        for (int ch = 0; ch < 2; ++ch) result.append(audio.getReadPointer(ch), 256 * sizeof(float));
    }
    p.releaseResources(); p.setPlayHead(nullptr); return result;
}
int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string(argv[1]) == "--logic-tests")
            return backScratch::auditTests::runLogic(juce::File(argv[2]));
        if (argc == 2 && std::string(argv[1]) == "--processor-tests")
            return backScratch::auditTests::runProcessors();
    } catch (const std::exception& e) { std::cerr << "FAIL: " << e.what() << '\n'; return 1; }
    if (argc != 3) return 2;
    const bool capture = std::string(argv[1]) == "--capture";
    if (!capture && std::string(argv[1]) != "--verify") return 2;
    const auto root = juce::File(argv[2]);
    if (capture && root.findChildFiles(juce::File::findFiles, false, "*.state").size()) {
        std::cerr << "Refusing to overwrite the baseline\n"; return 3;
    }
    if (capture && root.createDirectory().failed()) return 3;
    Processor::setUserPresetRootForTesting(root.getChildFile("user"));
    const auto factories = int(backScratch::bankPresets().size());
    if (capture) {
        for (int n = 0; n < factories + 10; ++n) {
            Processor p;
            if (n < factories) p.selectBankPreset(n);
            else if (n < factories + 9) { p.setPhraseLocked(false); p.randomizePattern(); }
            else for (auto* v : p.getParameters()) {
                // Endpoints ensure discrete parameters also leave their defaults.
                v->setValueNotifyingHost(v->getDefaultValue() < .5f ? 1.0f : 0.0f);
            }
            juce::MemoryBlock state; p.getStateInformation(state);
            const auto stem = juce::String(n).paddedLeft('0', 3);
            Processor recalled; recalled.setStateInformation(state.getData(), int(state.getSize()));
            auto parameters = values(recalled), audio = render(recalled);
            const auto write = [&](const char* ext, const juce::MemoryBlock& b) {
                return root.getChildFile(stem + ext).replaceWithData(b.getData(), b.getSize());
            };
            if (!write(".state", state) || !write(".parameters", parameters) || !write(".audio", audio)) return 3;
        }
        root.getChildFile("baseline.txt").replaceWithText("BACK-SCRATCH 0.11.5, captured before audit edits, 2026-11-17\n"
            + juce::String(factories) + " factory bank states + 9 RANDOMIZE rolls + 1 all-off-default state.\n"
            "48000 Hz stereo, 131072 frames/state, 123 BPM, includes host bypass. Native float bytes.\n");
    }
    int total = 0, failures = 0;
    for (const auto& f : root.findChildFiles(juce::File::findFiles, false, "*.state")) {
        juce::MemoryBlock state, parameters, audio;
        if (!f.loadFileAsData(state) || !f.withFileExtension("parameters").loadFileAsData(parameters)
            || !f.withFileExtension("audio").loadFileAsData(audio)) return 3;
        Processor p; p.setStateInformation(state.getData(), int(state.getSize()));
        const bool sameValues = values(p) == parameters;
        const bool sameAudio = render(p) == audio;
        ++total;
        if (!sameValues || !sameAudio) { ++failures; std::cerr << "FAIL " << f.getFileName() << " values=" << sameValues << " audio=" << sameAudio << '\n'; }
    }
    std::cout << "AuditCompatibility: " << total << " states, " << total * 131072LL
              << " stereo frames, " << failures << " failures (exact parameter/audio bytes)\n";
    return failures || total < 20 ? 1 : 0;
}
