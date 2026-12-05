#pragma once
#include <juce_core/juce_core.h>
#include <map>
#include <optional>
#include <vector>
#include "VfdPresetFiles.h"

// Factory and user presets. A preset is a complete set of control values (everything except HARVEST).
// User presets are XML files in <root>/<Folder>/<Name>.ehpreset; saving never overwrites an existing file.
namespace energy::presets {
struct Preset {
    juce::String folder, name, note;
    std::map<juce::String,float> values;
    bool factory = true;
    juce::File file;
};
const std::vector<Preset>& factory();
juce::StringArray factoryFolders();
// ENERGY_HARVESTER_PRESET_ROOT overrides the location (tests); otherwise $HOME/Library/Application Support/
// ENERGY HARVESTER/Presets on macOS, using $HOME so a redirected home (validators, tests) never reaches the real
// folder, %APPDATA%\ENERGY HARVESTER\Presets on Windows and ~/.config/ENERGY HARVESTER/Presets on Linux.
juce::File userRoot();
juce::StringArray userFolders(const juce::File& root);
std::vector<Preset> userPresets(const juce::File& root);
std::optional<Preset> read(const juce::File& file);
// Writes a new file and never replaces one: a taken name gets a numbered suffix. Creates the folder if needed.
juce::Result save(const juce::File& root, const juce::String& folder, const juce::String& name,
                  const std::map<juce::String,float>& values, juce::File& written);
// Same XML payload and filename sanitizer; publication is verified and replacement is explicit.
juce::MemoryBlock serialize(const juce::String& actualName,const std::map<juce::String,float>& values);
vfd::ui::SaveBackend saveBackend(const juce::File& root,const juce::String& folder,const std::map<juce::String,float>& values);
juce::String cleanName(const juce::String& text);
// The preset strip's shuffle: an index into `list`, uniform over every preset except the loaded one (any preset labelled
// folder / name), or nothing when there is no other preset to load.
std::optional<size_t> randomPick(const std::vector<Preset>& list, const juce::String& folder, const juce::String& name,
                                 juce::Random& random);
inline constexpr const char* extension = ".ehpreset";
}
