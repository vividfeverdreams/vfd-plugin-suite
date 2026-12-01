#pragma once
#include "VfdUiLogic.h"
#include <juce_core/juce_core.h>
#include <cerrno>
#include <filesystem>
#include <functional>
#include <system_error>
#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#if !defined(_WINDOWS_) && !defined(_WINBASE_)
extern "C" {
__declspec(dllimport) int __stdcall MoveFileExW(const wchar_t* lpExistingFileName,
                                                const wchar_t* lpNewFileName,
                                                unsigned long dwFlags);
__declspec(dllimport) unsigned long __stdcall GetLastError(void);
}
#endif
#else
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/syscall.h>
#ifndef RENAME_NOREPLACE
#define RENAME_NOREPLACE (1u << 0)
#endif
#endif
#endif

namespace vfd::ui {
namespace detail {

inline std::filesystem::path toFilesystemPath(const juce::File& file)
{
   #if defined(_WIN32)
    return std::filesystem::path(file.getFullPathName().toWideCharPointer());
   #else
    return std::filesystem::path(file.getFullPathName().toRawUTF8());
   #endif
}

inline bool isFileExistsError(const std::error_code& error) noexcept
{
    if (!error) return false;
   #if defined(_WIN32)
    if (error.category() == std::system_category() && (error.value() == 80 || error.value() == 183))
        return true;
   #endif
    return error == std::errc::file_exists;
}

inline bool isHardLinkUnsupported(const std::error_code& error) noexcept
{
    if (!error) return false;
   #if defined(_WIN32)
    if (error.category() == std::system_category()) {
        const int code = error.value();
        // ERROR_INVALID_FUNCTION(1), ERROR_ACCESS_DENIED(5), ERROR_NOT_SAME_DEVICE(17),
        // ERROR_NOT_SUPPORTED(50), ERROR_INVALID_PARAMETER(87)
        if (code == 1 || code == 5 || code == 17 || code == 50 || code == 87) return true;
    }
   #endif
    return error == std::errc::operation_not_supported
        || error == std::errc::function_not_supported
        || error == std::errc::operation_not_permitted
        || error == std::errc::invalid_argument
        || error == std::errc::cross_device_link;
}

inline WriteResult writeExclusiveNew(const std::filesystem::path& targetPath, const juce::MemoryBlock& bytes)
{
   #if defined(_WIN32)
    int fd = -1;
    const errno_t openErr = ::_wsopen_s(&fd, targetPath.c_str(),
                                        _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY,
                                        _SH_DENYRW, _S_IREAD | _S_IWRITE);
    if (openErr == EEXIST) return { false, "That name is now in use. Save again to choose a copy." };
    if (openErr != 0 || fd < 0)
        return { false, "Couldn't save this name: " + std::generic_category().message(openErr) + ". Try another name or folder." };
    const auto* ptr = static_cast<const char*>(bytes.getData());
    size_t remaining = bytes.getSize();
    bool ok = true;
    while (remaining > 0) {
        const unsigned int chunk = static_cast<unsigned int>(remaining > (size_t(1) << 24) ? (size_t(1) << 24) : remaining);
        const int written = ::_write(fd, ptr, chunk);
        if (written <= 0) { ok = false; break; }
        ptr += written;
        remaining -= static_cast<size_t>(written);
    }
    if (ok && ::_commit(fd) != 0) ok = false;
    if (::_close(fd) != 0) ok = false;
    if (!ok) {
        std::error_code rmErr;
        std::filesystem::remove(targetPath, rmErr);
        return { false, "Couldn't write in this folder. Check its permissions and try again." };
    }
    return { true, {} };
   #else
    const int fd = ::open(targetPath.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0) {
        if (errno == EEXIST) return { false, "That name is now in use. Save again to choose a copy." };
        return { false, "Couldn't save this name: " + std::generic_category().message(errno) + ". Try another name or folder." };
    }
    const auto* ptr = static_cast<const char*>(bytes.getData());
    size_t remaining = bytes.getSize();
    bool ok = true;
    while (remaining > 0) {
        const ssize_t written = ::write(fd, ptr, remaining);
        if (written < 0) {
            if (errno == EINTR) continue;
            ok = false;
            break;
        }
        if (written == 0) { ok = false; break; }
        ptr += written;
        remaining -= static_cast<size_t>(written);
    }
    if (ok && ::fsync(fd) != 0 && errno != EINVAL && errno != EROFS && errno != ENOTSUP) ok = false;
    if (::close(fd) != 0) ok = false;
    if (!ok) {
        std::error_code rmErr;
        std::filesystem::remove(targetPath, rmErr);
        return { false, "Couldn't write in this folder. Check its permissions and try again." };
    }
    return { true, {} };
   #endif
}

inline WriteResult publishNoOverwriteFallback(const std::filesystem::path& tempPath,
                                              const std::filesystem::path& targetPath,
                                              const juce::MemoryBlock& bytes)
{
   #if defined(_WIN32)
    // MoveFileExW without MOVEFILE_REPLACE_EXISTING atomically renames the verified temp file
    // and fails with ERROR_ALREADY_EXISTS if target appeared concurrently.
    if (::MoveFileExW(tempPath.c_str(), targetPath.c_str(), 0) != 0)
        return { true, {} };
    const unsigned long winErr = ::GetLastError();
    if (winErr == 183ul || winErr == 80ul) // ERROR_ALREADY_EXISTS / ERROR_FILE_EXISTS
        return { false, "That name is now in use. Save again to choose a copy." };
    if (winErr == 1ul || winErr == 50ul || winErr == 87ul) // ERROR_INVALID_FUNCTION / ERROR_NOT_SUPPORTED / ERROR_INVALID_PARAMETER
        return writeExclusiveNew(targetPath, bytes);
    const std::error_code err(static_cast<int>(winErr), std::system_category());
    return { false, "Couldn't save this name: " + err.message() + ". Try another name or folder." };
   #elif defined(__APPLE__)
    if (::renamex_np(tempPath.c_str(), targetPath.c_str(), RENAME_EXCL) == 0)
        return { true, {} };
    const int err = errno;
    if (err == EEXIST) return { false, "That name is now in use. Save again to choose a copy." };
    if (err == ENOTSUP || err == EOPNOTSUPP || err == ENOSYS || err == EINVAL || err == EPERM)
        return writeExclusiveNew(targetPath, bytes);
    return { false, "Couldn't save this name: " + std::generic_category().message(err) + ". Try another name or folder." };
   #elif defined(__linux__) && defined(SYS_renameat2)
    if (::syscall(SYS_renameat2, AT_FDCWD, tempPath.c_str(), AT_FDCWD, targetPath.c_str(), RENAME_NOREPLACE) == 0)
        return { true, {} };
    const int err = errno;
    if (err == EEXIST) return { false, "That name is now in use. Save again to choose a copy." };
    if (err == ENOSYS || err == ENOTSUP || err == EOPNOTSUPP || err == EINVAL || err == EPERM)
        return writeExclusiveNew(targetPath, bytes);
    return { false, "Couldn't save this name: " + std::generic_category().message(err) + ". Try another name or folder." };
   #else
    (void) tempPath;
    return writeExclusiveNew(targetPath, bytes);
   #endif
}

template <typename HardLinkFn>
inline WriteResult writePresetVerifiedWithLink(const juce::File& target,
                                               const juce::MemoryBlock& bytes,
                                               bool replace,
                                               HardLinkFn&& hardLinkFn)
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
        const auto tempPath = toFilesystemPath(temp.getFile());
        const auto targetPath = toFilesystemPath(target);
        std::error_code error;
        hardLinkFn(tempPath, targetPath, error);
        if (error) {
            if (isFileExistsError(error))
                return { false, "That name is now in use. Save again to choose a copy." };
            if (isHardLinkUnsupported(error)) {
                const auto fallback = publishNoOverwriteFallback(tempPath, targetPath, bytes);
                if (!fallback.ok) return fallback;
            } else {
                return { false, "Couldn't save this name: " + error.message() + ". Try another name or folder." };
            }
        }
    }
    readback.reset();
    if (!target.loadFileAsData(readback) || readback != bytes)
        return { false, "Couldn't read back the saved preset. Check the folder and try again." };
    return { true, {} };
}

} // namespace detail

// Pure file operation: no dialogs, no preset metadata/parameter changes, no new format.
inline WriteResult writePresetVerified(const juce::File& target, const juce::MemoryBlock& bytes, bool replace)
{
    return detail::writePresetVerifiedWithLink(
        target, bytes, replace,
        [](const std::filesystem::path& from, const std::filesystem::path& to, std::error_code& error) {
            std::filesystem::create_hard_link(from, to, error);
        });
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
