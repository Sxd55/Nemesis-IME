#pragma once
#include "LocalMemoryStore.h"

namespace imesettings {
// A new generation tombstone makes active applications discard stale caches.
// Never DeleteFile: absence alone cannot distinguish a clear from first use.
inline bool ClearLocalMemory(const std::string& directory, std::vector<std::string>* failed = nullptr) {
    if (directory.empty()) {
        if (failed) failed->push_back("invalid-data-directory");
        return false;
    }
    bool ok = true;
    for (const auto* name : {"tip_windows_readings.tsv", "tip_windows_words.tsv", "tip_windows_context.tsv"}) {
        const auto path = directory + "/" + name;
        bool cleared = false;
        for (int attempt = 0; attempt < 5 && !cleared; ++attempt) {
            cleared = py::memory::ClearStoreFile(path);
            if (!cleared && attempt < 4) Sleep(10);
        }
        if (!cleared) { ok = false; if (failed) failed->push_back(name); }
    }
    return ok;
}
inline void NotifyMemoryReload() {
    PostMessageW(HWND_BROADCAST, RegisterWindowMessageW(L"MMFREE_MEMORY_RELOAD"), 0, 0);
}
struct ForgetReadingResult {
    bool complete = false;
    bool selectedWordRetained = true;
    std::vector<std::string> changed, failed;
};
// The word lock is acquired first and kept through all related operations. Its
// optimistic confirmation is checked before any channel changes. These remain
// separate durable files: partial completion is explicitly reported, and the
// visible word is retained when a related file fails so a retry remains usable.
inline ForgetReadingResult ForgetReadingMemory(const std::string& directory,
                                               const std::vector<std::string>& fields,
                                               const std::string& expectedRevision) {
    ForgetReadingResult result;
    if (directory.empty() || fields.size() != 2 || expectedRevision.empty()) {
        result.failed.push_back("invalid-selection"); return result;
    }
    for (const auto& f : fields) if (!py::memory::SafeField(f)) {
        result.failed.push_back("invalid-selection"); return result;
    }
    py::memory::Store word(2), parse(2), bigram(3);
    bool prepared = false;
    const bool done = word.ForgetMatchingFile(directory + "/tip_windows_words.tsv", "word", fields, fields, expectedRevision, [&] {
        prepared = true;
        if (parse.ForgetMatchingFile(directory + "/tip_windows_readings.tsv", "parse", {fields[0]})) result.changed.push_back("tip_windows_readings.tsv");
        else result.failed.push_back("tip_windows_readings.tsv");
        if (bigram.ForgetMatchingFile(directory + "/tip_windows_context.tsv", "right", fields)) result.changed.push_back("tip_windows_context.tsv");
        else result.failed.push_back("tip_windows_context.tsv");
        return result.failed.empty();
    });
    if (done) {
        result.changed.push_back("tip_windows_words.tsv"); result.complete = true; result.selectedWordRetained = false;
    } else if (!prepared || result.failed.empty()) result.failed.push_back("tip_windows_words.tsv");
    if (!result.changed.empty()) NotifyMemoryReload();
    return result;
}
// An explicit settings action: back up all channels before clearing any of them.
inline bool BackupAndClearLocalMemory(const std::string& directory, std::string* backupDirectory,
                                     std::vector<std::string>* failed=nullptr) {
    if(directory.empty())return false;
    const auto backup=std::filesystem::u8path(directory)/"memory-backups"/py::memory::UniqueId();
    std::error_code error;std::filesystem::create_directories(backup,error);
    if(error){if(failed)failed->push_back("backup-directory");return false;}
    const char* names[]={"tip_windows_readings.tsv","tip_windows_words.tsv","tip_windows_context.tsv"};
    for(int i=0;i<3;++i) {
        py::memory::Store store(i==2?3:2);
        if(!store.Load(directory+"/"+names[i])||!store.Export((backup/names[i]).u8string())) {
            if(failed)failed->push_back(std::string("backup: ")+names[i]);return false;
        }
    }
    if(backupDirectory)*backupDirectory=backup.u8string();
    return ClearLocalMemory(directory,failed);
}
}
