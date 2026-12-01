#include "VfdPresetFiles.h"
#include <iostream>
#include <thread>
#include <atomic>
int main(){
    int checks=0, failures=0;
    auto check=[&](bool ok,const char* s){++checks;if(!ok){++failures;std::cerr<<"FAIL "<<s<<'\n';}};
    auto root=juce::File(VFD_SHARED_TEST_DIR).getChildFile("Results/file-fixtures");root.createDirectory();
    const juce::MemoryBlock old("original\0bytes",14), next("new\0preset\xff",11);
    auto target=root.getChildFile("Exact.preset");target.deleteFile();
    check(vfd::ui::writePresetVerified(target,old,false).ok,"first verified write");
    check(!vfd::ui::writePresetVerified(target,next,false).ok,"no implicit overwrite");
    juce::MemoryBlock data;data.reset();target.loadFileAsData(data);check(data==old,"existing bytes intact");
    check(vfd::ui::writePresetVerified(target,next,true).ok,"explicit replacement");data.reset();target.loadFileAsData(data);check(data==next,"binary bytes exact including NUL");
    check(!vfd::ui::writePresetVerified(target,{},true).ok,"serialization failure");data.reset();target.loadFileAsData(data);check(data==next,"serialization failure preserves file");
    auto blocked=root.getChildFile("Blocked");blocked.replaceWithText("file");
    check(!vfd::ui::writePresetVerified(blocked.getChildFile("Child.preset"),next,false).ok,"bad folder fails");
    auto race=root.getChildFile("Race.preset");race.deleteFile();
    std::atomic<int> winners{0};
    std::thread first([&]{if(vfd::ui::writePresetVerified(race,old,false).ok)++winners;});
    std::thread second([&]{if(vfd::ui::writePresetVerified(race,next,false).ok)++winners;});
    first.join();second.join();data.reset();race.loadFileAsData(data);
    check(winners.load()==1&&(data==old||data==next),"concurrent save never replaces winner");
    auto backend=vfd::ui::presetFileBackend([&](const juce::String& n){return root.getChildFile(n+".preset");},[&](const juce::String&){return old;});
    root.getChildFile("Exact 2.preset").deleteFile();vfd::ui::SaveFlow flow;flow.name="Exact";flow.submit(backend);flow.choose(vfd::ui::CollisionChoice::copy,backend);
    check(flow.savedName=="Exact 2","real numbered file");data.reset();root.getChildFile("Exact 2.preset").loadFileAsData(data);check(data==old,"real copy readback");
    auto noOpen=vfd::ui::showPresetFolder(root,[](const juce::File&){return false;});check(noOpen.failed()&&noOpen.getErrorMessage().contains(root.getFullPathName()),"opener failure includes path");
    bool opened=false;auto noFolder=vfd::ui::showPresetFolder(blocked.getChildFile("folder"),[&](const juce::File&){opened=true;return true;});check(noFolder.failed()&&!opened,"folder failure never invokes opener");
    check(vfd::ui::showPresetFolder(root,[](const juce::File&){return true;}).wasOk(),"folder success");

    // F-18: Unicode preset folder and filename (non-ASCII + characters outside Windows-1252).
    const auto unicodeFolder = root.getChildFile(juce::String::fromUTF8("Pr\xc3\xa8sets \xe2\x80\x93 \xc3\xbc"));
    unicodeFolder.deleteRecursively();
    const auto unicodeTarget = unicodeFolder.getChildFile(juce::String::fromUTF8("Caf\xc3\xa9 \xe2\x80\x93 \xe3\x83\x86\xe3\x82\xb9\xe3\x83\x88.preset"));
    check(vfd::ui::writePresetVerified(unicodeTarget, old, false).ok, "unicode folder/name first write");
    data.reset(); unicodeTarget.loadFileAsData(data);
    check(data == old, "unicode folder/name readback");
    check(!vfd::ui::writePresetVerified(unicodeTarget, next, false).ok, "unicode folder/name no implicit overwrite");
    data.reset(); unicodeTarget.loadFileAsData(data);
    check(data == old, "unicode folder/name preserves existing bytes");
    check(vfd::ui::writePresetVerified(unicodeTarget, next, true).ok, "unicode folder/name explicit replacement");
    data.reset(); unicodeTarget.loadFileAsData(data);
    check(data == next, "unicode folder/name replace readback");
    auto unicodeBackend = vfd::ui::presetFileBackend(
        [&](const juce::String& n) { return unicodeFolder.getChildFile(n + ".preset"); },
        [&](const juce::String&) { return old; });
    vfd::ui::SaveFlow unicodeFlow;
    unicodeFlow.name = "Caf\xc3\xa9 \xe2\x80\x93 \xe3\x83\x86\xe3\x82\xb9\xe3\x83\x88";
    unicodeFlow.submit(unicodeBackend);
    check(unicodeFlow.stage == vfd::ui::SaveStage::collision, "unicode SaveFlow detects collision");
    unicodeFlow.choose(vfd::ui::CollisionChoice::copy, unicodeBackend);
    check(unicodeFlow.stage == vfd::ui::SaveStage::saved && unicodeFlow.savedName == "Caf\xc3\xa9 \xe2\x80\x93 \xe3\x83\x86\xe3\x82\xb9\xe3\x83\x88 2",
          "unicode SaveFlow numbered copy");

    // F-18: hard-link-unsupported fallback (FAT32/exFAT/SMB/cloud) preserves atomic no-overwrite and Unicode paths.
    auto simulateUnsupported = [](const std::filesystem::path&, const std::filesystem::path&, std::error_code& err) {
       #if defined(_WIN32)
        err = std::error_code(1 /* ERROR_INVALID_FUNCTION */, std::system_category());
       #else
        err = std::make_error_code(std::errc::operation_not_supported);
       #endif
    };
    const auto fallbackTarget = unicodeFolder.getChildFile(juce::String::fromUTF8("Fallback \xe2\x80\x93 \xc3\xbc.preset"));
    fallbackTarget.deleteFile();
    check(vfd::ui::detail::writePresetVerifiedWithLink(fallbackTarget, old, false, simulateUnsupported).ok,
          "hard-link-unsupported fallback writes in unicode folder");
    data.reset(); fallbackTarget.loadFileAsData(data);
    check(data == old, "hard-link-unsupported fallback readback exact");
    check(!vfd::ui::detail::writePresetVerifiedWithLink(fallbackTarget, next, false, simulateUnsupported).ok,
          "hard-link-unsupported fallback never overwrites existing");
    data.reset(); fallbackTarget.loadFileAsData(data);
    check(data == old, "hard-link-unsupported fallback preserves existing bytes");
    // Also verify portable std::errc::operation_not_supported and Windows ERROR_NOT_SUPPORTED (50).
    const auto fallbackNotSupported = unicodeFolder.getChildFile("FallbackNotSupported.preset");
    fallbackNotSupported.deleteFile();
    auto simulateNotSupported = [](const std::filesystem::path&, const std::filesystem::path&, std::error_code& err) {
        err = std::make_error_code(std::errc::operation_not_supported);
    };
    check(vfd::ui::detail::writePresetVerifiedWithLink(fallbackNotSupported, next, false, simulateNotSupported).ok,
          "hard-link operation_not_supported fallback succeeds");
    // Unrelated hard-link error (e.g. io_error) must fail without falling back.
    const auto fatalTarget = unicodeFolder.getChildFile("FatalLinkError.preset");
    fatalTarget.deleteFile();
    auto simulateIoError = [](const std::filesystem::path&, const std::filesystem::path&, std::error_code& err) {
        err = std::make_error_code(std::errc::io_error);
    };
    check(!vfd::ui::detail::writePresetVerifiedWithLink(fatalTarget, old, false, simulateIoError).ok && !fatalTarget.exists(),
          "non-unsupported hard-link error does not fall back");
    // Concurrent race under hard-link-unsupported fallback must still allow exactly one winner.
    const auto fallbackRace = unicodeFolder.getChildFile("FallbackRace.preset");
    fallbackRace.deleteFile();
    std::atomic<int> fallbackWinners{0};
    std::thread fbFirst([&] { if (vfd::ui::detail::writePresetVerifiedWithLink(fallbackRace, old, false, simulateUnsupported).ok) ++fallbackWinners; });
    std::thread fbSecond([&] { if (vfd::ui::detail::writePresetVerifiedWithLink(fallbackRace, next, false, simulateUnsupported).ok) ++fallbackWinners; });
    fbFirst.join(); fbSecond.join();
    data.reset(); fallbackRace.loadFileAsData(data);
    check(fallbackWinners.load() == 1 && (data == old || data == next),
          "hard-link-unsupported fallback concurrent race keeps single winner");
    // Secondary exclusive-create fallback (O_EXCL / _wsopen_s CREATE_NEW) also enforces no-overwrite and Unicode paths.
    const auto exclTarget = unicodeFolder.getChildFile(juce::String::fromUTF8("Exclusive \xe2\x80\x93 \xc3\xbc.preset"));
    exclTarget.deleteFile();
    const auto exclPath = vfd::ui::detail::toFilesystemPath(exclTarget);
    check(vfd::ui::detail::writeExclusiveNew(exclPath, old).ok, "writeExclusiveNew creates unicode file");
    check(!vfd::ui::detail::writeExclusiveNew(exclPath, next).ok, "writeExclusiveNew refuses overwrite");
    data.reset(); exclTarget.loadFileAsData(data);
    check(data == old, "writeExclusiveNew preserves winner bytes");

    std::cout<<"UiFileTests: "<<checks<<" checks, "<<failures<<" failures\n";return failures?1:0;
}
