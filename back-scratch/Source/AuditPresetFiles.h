#pragma once
#include "VfdPresetFiles.h"

namespace backScratch::auditUi {
// Keep the existing legal-filename resolver, extension, XML schema and CRLF bytes.
inline juce::File presetFile(const juce::File& folder, const juce::String& name) {
    return folder.getChildFile(juce::File::createLegalFileName(name) + ".backscratch");
}
inline juce::MemoryBlock presetBytes(const juce::XmlElement* xml) {
    juce::MemoryOutputStream bytes;
    if (xml) bytes.writeText(xml->toString(), false, false, "\r\n");
    return bytes.getMemoryBlock();
}
inline juce::File fromFilesystemPath(const std::filesystem::path& path) {
   #if defined(_WIN32)
    return juce::File(juce::String(path.wstring().c_str()));
   #else
    return juce::File(juce::String::fromUTF8(path.string().c_str()));
   #endif
}
inline bool validUserFolder(const juce::File& root, const juce::String& relative) {
    const auto clean = relative.trim();
    if (juce::File::isAbsolutePath(clean) || clean.containsAnyOf(":\\")) return false;
    for (const auto& part : juce::StringArray::fromTokens(clean, "/", ""))
        if (part == "." || part == ".." || part != juce::File::createLegalFileName(part)) return false;
    std::error_code error;
    const auto canonicalRoot = std::filesystem::weakly_canonical(vfd::ui::detail::toFilesystemPath(root), error);
    if (error) return false;
    const auto target = clean.isEmpty() ? root : root.getChildFile(clean);
    const auto canonicalTarget = std::filesystem::weakly_canonical(vfd::ui::detail::toFilesystemPath(target), error);
    if (error) return false;
    const auto rootFile = fromFilesystemPath(canonicalRoot), targetFile = fromFilesystemPath(canonicalTarget);
    return targetFile == rootFile || targetFile.isAChildOf(rootFile);
}
inline vfd::ui::SaveBackend presetBackend(const juce::File& root, const juce::String& relative,
    std::function<juce::MemoryBlock(const juce::String&)> serialize)
{
    if (!validUserFolder(root, relative)) return { [](const std::string&) { return false; }, [](const std::string&, bool) {
        return vfd::ui::WriteResult{false, "Use a folder inside USER, without absolute paths or .."}; } };
    const auto folder = relative.trim().isEmpty() ? root : root.getChildFile(relative.trim());
    auto backend = vfd::ui::presetFileBackend([folder](const juce::String& name) { return presetFile(folder, name); },
        std::move(serialize));
    const auto writer = backend.writeAndVerify;
    backend.writeAndVerify = [writer](const std::string& candidate, bool replace) {
        const auto name = juce::File::createLegalFileName(juce::String::fromUTF8(candidate.c_str()));
        if (name.trim().isEmpty()) return vfd::ui::WriteResult{false, "Enter a preset name with letters or numbers."};
        return writer(candidate, replace);
    };
    return backend;
}
}
