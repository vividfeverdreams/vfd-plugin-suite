#pragma once
#include "VfdUiLogic.h"
#include <juce_core/juce_core.h>
#include <filesystem>

namespace vfd::ui {
// Pure file operation: no dialogs, no preset metadata/parameter changes, no new format.
inline WriteResult writePresetVerified(const juce::File& target, const juce::MemoryBlock& bytes, bool replace)
{
    if (bytes.isEmpty()) return { false, "Couldn't create the preset data. Try again." };
    const auto folder = target.getParentDirectory();
    if (const auto result = folder.createDirectory(); result.failed())
        return { false, ("Couldn't create the presets folder: " + result.getErrorMessage()).toStdString() };
    if (!replace && target.exists()) return { false, "That name is now in use. Save again to choose a copy." };
    juce::TemporaryFile temp(target);
    if (!temp.getFile().replaceWithData(bytes.getData(), bytes.getSize()))
        return { false, "Couldn't write in this folder. Check its permissions and try again." };
    juce::MemoryBlock readback;
    if (!temp.getFile().loadFileAsData(readback) || readback != bytes)
        return { false, "Couldn't verify the written preset. Try again." };
    if (replace) {
        if (!temp.overwriteTargetFileWithTemporary()) return { false, "Couldn't replace the preset. Check its permissions and try again." };
    } else {
        // Atomically publish without replacing a file that appeared after the name check.
        // Both paths are in the same directory/filesystem; TemporaryFile removes the staging link.
        std::error_code error;
        std::filesystem::create_hard_link(std::filesystem::path(temp.getFile().getFullPathName().toStdString()),
                                          std::filesystem::path(target.getFullPathName().toStdString()), error);
        if (error) return { false, "Couldn't save this name: " + error.message() + ". Try another name or folder." };
    }
    readback.reset();
    if (!target.loadFileAsData(readback) || readback != bytes)
        return { false, "Couldn't read back the saved preset. Check the folder and try again." };
    return { true, {} };
}

// Resolve with the plug-in's EXISTING filename sanitiser, extension and folder rules.
// Serialize with the EXISTING serializer, substituting candidate name into metadata.
inline SaveBackend presetFileBackend(std::function<juce::File(const juce::String&)> resolve,
                                     std::function<juce::MemoryBlock(const juce::String&)> serialize)
{
    return { [resolve](const std::string& name) { return resolve(juce::String::fromUTF8(name.c_str())).exists(); },
        [resolve, serialize](const std::string& name, bool replace) {
            const auto text = juce::String::fromUTF8(name.c_str());
            return writePresetVerified(resolve(text), serialize(text), replace);
        } };
}

// Call off the audio thread. Inject opener in console tests; native opener is supplied by VfdUiKit.
inline juce::Result showPresetFolder(const juce::File& folder, const std::function<bool(const juce::File&)>& opener)
{
    const auto created = folder.createDirectory();
    if (created.failed()) return juce::Result::fail("Can't open the presets folder. Check this folder's permissions:\n"
                                                  + folder.getFullPathName() + "\n" + created.getErrorMessage());
    if (!opener(folder)) return juce::Result::fail("Can't open the presets folder in the file browser:\n" + folder.getFullPathName());
    return juce::Result::ok();
}
} // namespace vfd::ui
