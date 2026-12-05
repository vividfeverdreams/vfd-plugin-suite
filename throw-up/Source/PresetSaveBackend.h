#pragma once
#include "ThrowUpProcessor.h"
#include "VfdPresetFiles.h"

namespace throwup::ui {
// Snapshot the room at dialog-open, then substitute only the candidate name.
inline vfd::ui::SaveBackend saveBackend(const juce::String& folder, const juce::MemoryBlock& snapshot)
{
    const auto clean=folder.trim();
    const bool badFolder=juce::File::isAbsolutePath(clean)||clean.contains("..")||clean.containsAnyOf("/\\")
        || (clean.isNotEmpty() && juce::File::createLegalFileName(clean)!=clean);
    auto base=vfd::ui::presetFileBackend(
        [clean](const juce::String& name) { return ThrowUpProcessor::userPresetFile(clean,name); },
        [snapshot](const juce::String& name) {
            auto xml=juce::XmlDocument::parse(snapshot.toString());
            if(!xml)return juce::MemoryBlock();
            xml->setAttribute("name",name.trim());
            juce::MemoryOutputStream stream;xml->writeTo(stream);return stream.getMemoryBlock();
        });
    const auto write=base.writeAndVerify;
    base.writeAndVerify=[write,badFolder](const std::string& name,bool replace) -> vfd::ui::WriteResult {
        if(badFolder)return {false,"Choose a folder name inside your presets folder."};
        const auto legal=juce::File::createLegalFileName(juce::String::fromUTF8(name.c_str()).trim());
        if(legal.isEmpty()||legal=="."||legal=="..")return {false,"Enter a valid preset name."};
        return write(name,replace);
    };
    if(badFolder)base.exists=[](const std::string&){return false;};
    return base;
}
}
