// LocalMemoryStore.h - local-only learning transactions. No I/O on Record().
// Save() runs from idle flush: durable event journal -> merged atomic snapshot.
// Legacy TSV rows remain readable; comment metadata carries exact evidence and
// per-writer acknowledgements. Never merge an old process's full memory image.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <climits>
#include <cmath>
#include <cerrno>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace py { namespace memory {
inline std::wstring Wide(const std::string& value) {
    if (value.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), (int)value.size(), nullptr, 0);
    if (!n) return {};
    std::wstring out(n, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), (int)value.size(), &out[0], n);
    return out;
}
inline std::string UniqueId() {
    static std::atomic<unsigned long long> serial{0};
    FILETIME ft{}; GetSystemTimeAsFileTime(&ft);
    const auto tick = (static_cast<unsigned long long>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    return std::to_string(GetCurrentProcessId()) + "-" + std::to_string(tick) + "-" + std::to_string(++serial);
}
inline bool SafeField(const std::string& s) {
    return !s.empty() && s.size() <= 8192 && s.find_first_of("\t\r\n\0", 0, 4) == std::string::npos;
}
inline std::vector<std::string> Split(const std::string& line) {
    std::vector<std::string> out; size_t start = 0;
    for (;;) { size_t tab = line.find('\t', start); out.push_back(line.substr(start, tab - start));
        if (tab == std::string::npos) break; start = tab + 1; }
    return out;
}
inline std::string Join(const std::vector<std::string>& fields, size_t from = 0, size_t end = SIZE_MAX) {
    std::string result; end = (std::min)(end, fields.size());
    for (size_t i = from; i < end; ++i) { if (i != from) result += '\t'; result += fields[i]; }
    return result;
}
inline uint64_t Checksum(const std::string& text) {
    uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : text) { h ^= c; h *= 1099511628211ULL; }
    return h;
}
inline bool Number(const std::string& s, long long& v) {
    if (s.empty()) return false; char* end = nullptr; errno = 0;
    v = std::strtoll(s.c_str(), &end, 10); return !errno && end && *end == '\0';
}
inline long long Bounded(long long n) { return (std::max)(0LL, (std::min)(1000000000LL, n)); }
inline bool Timestamp(const std::string& s, double& value) {
    if (s.empty()) return false;
    char* end = nullptr; errno = 0; value = std::strtod(s.c_str(), &end);
    return !errno && end && *end == '\0' && std::isfinite(value) && value >= 0;
}
inline double Now() {
    FILETIME ft{}; GetSystemTimePreciseAsFileTime(&ft);
    const auto ticks = (static_cast<unsigned long long>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    return static_cast<double>(ticks - 116444736000000000ULL) / 10000000.0;
}
inline bool SamePath(const std::string& a, const std::string& b) {
    const auto full = [](const std::string& path) {
        auto wide = Wide(path); const DWORD n = GetFullPathNameW(wide.c_str(), 0, nullptr, nullptr);
        if (!n) return wide;
        std::wstring result(n, L'\0'); const DWORD written = GetFullPathNameW(wide.c_str(), n, &result[0], nullptr);
        if (!written || written >= n) return wide; result.resize(written);
        std::replace(result.begin(), result.end(), L'/', L'\\'); return result;
    };
    const auto left = full(a), right = full(b);
    return CompareStringOrdinal(left.c_str(), (int)left.size(), right.c_str(), (int)right.size(), TRUE) == CSTR_EQUAL;
}

class Lock {
    HANDLE file_ = INVALID_HANDLE_VALUE; OVERLAPPED ov_{}; bool held_ = false;
public:
    explicit Lock(const std::string& path) {
        auto wide = Wide(path + ".lock"); if (wide.empty()) return;
        file_ = CreateFileW(wide.c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_HIDDEN, nullptr);
        if (file_ == INVALID_HANDLE_VALUE) return;
        const ULONGLONG deadline = GetTickCount64() + 10;
        for (;;) {
            if (LockFileEx(file_, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &ov_)) { held_ = true; break; }
            if (GetLastError() != ERROR_LOCK_VIOLATION) break;
            if (GetTickCount64() >= deadline) break;
            Sleep(1);
        }
    }
    ~Lock() { if (held_) UnlockFileEx(file_, 0, 1, 0, &ov_); if (file_ != INVALID_HANDLE_VALUE) CloseHandle(file_); }
    explicit operator bool() const { return held_; }
};
inline bool DurableWrite(const std::string& path, const std::string& text, bool append = false) {
    auto wp = Wide(path); if (wp.empty()) return false;
    HANDLE h = CreateFileW(wp.c_str(), append ? FILE_APPEND_DATA : GENERIC_WRITE,
        FILE_SHARE_READ, nullptr, append ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok = text.size() <= MAXDWORD && WriteFile(h, text.data(), (DWORD)text.size(), &written, nullptr)
        && written == text.size() && FlushFileBuffers(h);
    CloseHandle(h); return ok;
}
inline bool AtomicWrite(const std::string& path, const std::string& text) {
    const auto tmp = path + ".tmp-" + UniqueId();
    if (!DurableWrite(tmp, text)) { DeleteFileW(Wide(tmp).c_str()); return false; }
    const bool ok = MoveFileExW(Wide(tmp).c_str(), Wide(path).c_str(),
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) DeleteFileW(Wide(tmp).c_str()); return ok;
}
inline std::string ReadGeneration(const std::string& path) {
    std::ifstream input{std::filesystem::u8path(path)}; std::string line;
    if (std::getline(input, line) && line.compare(0, 12, "#mnemosyne\t2") == 0) {
        auto f = Split(line); if (f.size() >= 3 && SafeField(f[2])) return f[2];
    }
    return "legacy";
}
// Does not load learned text. Keep the empty generation snapshot rather than
// DeleteFile(): an already-running application must not resurrect old memory.
inline bool ClearStoreFile(const std::string& path) {
    if (path.empty()) return false; Lock guard(path); if (!guard) return false;
    return AtomicWrite(path, "#mnemosyne\t2\t" + UniqueId() + "\n");
}

struct Row {
    long long strong = 0, weak = 0; double last = 0, strongLast = 0;
    int Count() const { return (int)(std::min)(1000000000LL, strong + weak / 3); }
};
struct Event { std::string generation, writer, key; long long seq = 0, strong = 0, weak = 0; double last = 0; };
struct Snapshot {
    std::string generation = "legacy";
    std::map<std::string, Row> rows;
    std::map<std::string, long long> seen;
};
struct ImportRow {
    std::vector<std::string> fields;
    long long count = 1;
    double last = 0;
};
struct ImportResult { size_t before = 0, after = 0, added = 0; };

class Store {
    size_t fields_;
    std::string path_, generation_ = "legacy", writer_ = UniqueId();
    long long seq_ = 0;
    bool bound_ = false;
    std::map<std::string, Row> rows_;
    std::vector<Event> pending_;
    double maxAgeDays_ = 60.0;
    size_t maxCap_ = 5000;
    static void Apply(std::map<std::string, Row>& rows, const Event& e) {
        auto& r = rows[e.key]; r.strong = Bounded(r.strong + e.strong);
        r.weak = Bounded(r.weak + e.weak);
        if (e.strong > 0 || e.weak > 0) r.last = (std::max)(r.last, e.last);
        if (e.strong > 0) r.strongLast = (std::max)(r.strongLast, e.last);
        if (!r.strong) r.strongLast = 0;
        if (!r.strong && !r.weak) rows.erase(e.key);
    }
    bool ReadSnapshot(const std::string& path, Snapshot& s) const {
        std::ifstream input{std::filesystem::u8path(path)};
        if (!input) return GetFileAttributesW(Wide(path).c_str()) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND;
        std::string line; bool modern = false;
        while (std::getline(input, line)) {
            if (line.size() > 65536) return false;
            auto f = Split(line);
            if (!f.empty() && f[0] == "#mnemosyne") {
                if (f.size() != 3 || f[1] != "2" || !SafeField(f[2])) return false;
                s.generation = f[2]; modern = true; continue;
            }
            if (modern && f.size() == 3 && f[0] == "#seen") { long long seq = 0; if (SafeField(f[1]) && Number(f[2], seq) && seq > 0) s.seen[f[1]] = seq; continue; }
            if (modern && (f.size() == fields_ + 4 || f.size() == fields_ + 5) && f[0] == "#row") {
                Row row; if (!Number(f[fields_ + 1], row.strong) || !Number(f[fields_ + 2], row.weak)) continue;
                bool valid = true; for (size_t i = 1; i <= fields_; ++i) if (!SafeField(f[i])) valid = false;
                if (!valid || !Timestamp(f[fields_ + 3], row.last)) continue;
                row.strong = Bounded(row.strong); row.weak = Bounded(row.weak);
                row.strongLast = row.strong ? row.last : 0;
                if (f.size() == fields_ + 5 && !Timestamp(f[fields_ + 4], row.strongLast)) continue;
                s.rows[Join(f, 1, fields_ + 1)] = row; continue;
            }
            if (modern || line.empty() || line[0] == '#' || f.size() < fields_) continue;
            bool valid = true; for (size_t i = 0; i < fields_; ++i) if (!SafeField(f[i])) valid = false;
            if (!valid) continue;
            Row row; row.strong = 1; row.last = (double)time(nullptr);
            if (f.size() > fields_) { long long count = 1; if (Number(f[fields_], count)) row.strong = Bounded(count); }
            if (f.size() > fields_ + 1 && !Timestamp(f[fields_ + 1], row.last)) continue;
            auto key = Join(f, 0, fields_); auto& old = s.rows[key];
            old.strong = (std::max)(old.strong, row.strong); old.last = (std::max)(old.last, row.last);
            old.strongLast = (std::max)(old.strongLast, row.strong ? row.last : 0);
        }
        return !input.bad();
    }
    static std::string Encode(const Event& e) {
        std::ostringstream out; out << e.generation << '\t' << e.writer << '\t' << e.seq << '\t'
            << e.strong << '\t' << e.weak << '\t' << std::setprecision(17) << e.last << '\t' << e.key;
        const auto body = out.str(); return "\n" + body + '\t' + std::to_string(Checksum(body)) + "\n";
    }
    std::vector<std::string> Journals(const std::string& path, bool legacy = false) const {
        std::vector<std::string> result; WIN32_FIND_DATAW fd{};
        const auto pattern = Wide(path + (legacy ? ".*.journal" : ".mjournal-*"));
        HANDLE h = FindFirstFileW(pattern.c_str(), &fd); if (h == INVALID_HANDLE_VALUE) return result;
        auto parent = std::filesystem::u8path(path).parent_path();
        do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) result.push_back((parent / fd.cFileName).u8string()); }
        while (FindNextFileW(h, &fd)); FindClose(h); return result;
    }
    bool ReplayLegacy(const std::string& path, Snapshot& s) const {
        // Only pre-clear generations may migrate old append-only journals. Their
        // file identity and line offset replace the event IDs absent in v1.
        if (s.generation != "legacy" || fields_ != 2) return true;
        HANDLE h = CreateFileW(Wide(path).c_str(), GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        BY_HANDLE_FILE_INFORMATION info{}; const bool identity = GetFileInformationByHandle(h, &info) != 0; CloseHandle(h);
        if (!identity) return false;
        const std::string writer = "legacy-" + std::to_string(info.dwVolumeSerialNumber) + "-"
            + std::to_string(info.nFileIndexHigh) + "-" + std::to_string(info.nFileIndexLow) + "-"
            + std::to_string(info.ftCreationTime.dwHighDateTime) + "-" + std::to_string(info.ftCreationTime.dwLowDateTime);
        std::ifstream input{std::filesystem::u8path(path)}; if (!input) return false;
        std::string line; long long seq = 0;
        while (std::getline(input, line)) {
            ++seq;
            if (input.eof()) break; // an unfinished final append is not yet an event
            if (line.empty() || line.size() > 65536 || seq <= s.seen[writer]) continue;
            const auto fields = Split(line);
            if (fields.size() != 2 || !SafeField(fields[0]) || !SafeField(fields[1])) continue;
            Event event; event.generation = "legacy"; event.writer = writer; event.seq = seq;
            event.key = Join(fields); event.strong = 1; event.last = Now();
            Apply(s.rows, event); s.seen[writer] = seq;
        }
        return !input.bad();
    }
    bool Replay(const std::string& path, Snapshot& s) const {
        std::ifstream input{std::filesystem::u8path(path)}; if (!input) return false;
        std::string line;
        while (std::getline(input, line)) {
            if (line.empty()) continue;
            if (line.size() > 65536) continue;
            auto end = line.rfind('\t'); if (end == std::string::npos) continue;
            const auto body = line.substr(0, end);
            if (line.substr(end + 1) != std::to_string(Checksum(body))) continue; // torn append is never a valid event
            auto f = Split(body); if (f.size() != fields_ + 6) continue;
            Event e; e.generation = f[0]; e.writer = f[1]; e.key = Join(f, 6);
            if (!SafeField(e.generation) || !SafeField(e.writer) || !Number(f[2], e.seq) || e.seq <= 0
                || !Number(f[3], e.strong) || !Number(f[4], e.weak) || !Timestamp(f[5], e.last)) continue;
            if ((e.strong != 0 && e.weak != 0) || (e.strong != -1 && e.strong != 0 && e.strong != 1)
                || (e.weak != -1 && e.weak != 0 && e.weak != 1) || (!e.strong && !e.weak)) continue;
            bool valid = true; for (size_t i = 6; i < f.size(); ++i) if (!SafeField(f[i])) valid = false;
            if (!valid) continue;
            if (e.generation != s.generation || e.seq <= s.seen[e.writer]) continue;
            Apply(s.rows, e); s.seen[e.writer] = e.seq;
        }
        return !input.bad();
    }
    static std::string Serialize(const Snapshot& s) {
        std::ostringstream out; out << "#mnemosyne\t2\t" << s.generation << '\n' << std::setprecision(17);
        for (const auto& seen : s.seen) out << "#seen\t" << seen.first << '\t' << seen.second << '\n';
        for (const auto& pair : s.rows) {
            const auto& r = pair.second;
            out << "#row\t" << pair.first << '\t' << r.strong << '\t' << r.weak << '\t' << r.last << '\t' << r.strongLast << '\n';
            if (r.Count()) out << pair.first << '\t' << r.Count() << '\t' << r.last << '\n';
        }
        return out.str();
    }
    void PruneRows(std::map<std::string, Row>& rows) const {
        const double oldest = (double)time(nullptr) - maxAgeDays_ * 86400.0;
        for (auto it = rows.begin(); it != rows.end();) {
            if (it->second.Count() <= 1 && it->second.last < oldest) it = rows.erase(it); else ++it;
        }
        if (rows.size() <= maxCap_) return;
        std::vector<std::pair<std::string, Row>> ranked(rows.begin(), rows.end());
        std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
            if (a.second.Count() != b.second.Count()) return a.second.Count() > b.second.Count();
            if (a.second.last != b.second.last) return a.second.last > b.second.last;
            return a.first < b.first;
        });
        rows.clear();
        for (size_t i = 0; i < maxCap_ && i < ranked.size(); ++i) rows.insert(ranked[i]);
    }
public:
    explicit Store(size_t fields = 2, size_t maxCap = 5000) : fields_(fields), maxCap_(maxCap) {}
    const std::map<std::string, Row>& Rows() const { return rows_; }
    void SetPrune(double maxAgeDays, size_t maxCap) { maxAgeDays_ = maxAgeDays; maxCap_ = maxCap; }
    int Pending() const { return (int)(std::min)(pending_.size(), static_cast<size_t>(INT_MAX)); }
    const Row* Find(const std::vector<std::string>& fields) const {
        auto found = rows_.find(Join(fields)); return found == rows_.end() ? nullptr : &found->second;
    }
    // Single-thread-owned, no locks, files or network. Positive evidence and its
    // inverse use the identical stable key, so undo never rewrites a full image.
    bool Record(const std::vector<std::string>& fields, bool explicitSelection = true, int delta = 1) {
        if (fields.size() != fields_ || !delta || (delta != 1 && delta != -1)) return false;
        for (const auto& field : fields) if (!SafeField(field)) return false;
        if (delta < 0) {
            const auto* old = Find(fields);
            if (!old || (explicitSelection ? old->strong : old->weak) <= 0) return false;
        }
        Event e; e.generation = bound_ ? generation_ : ""; e.writer = writer_; e.seq = ++seq_;
        e.key = Join(fields); e.strong = explicitSelection ? delta : 0; e.weak = explicitSelection ? 0 : delta;
        e.last = Now(); Apply(rows_, e); pending_.push_back(e); return true;
    }
    bool Load(const std::string& path) {
        if (path.empty()) return false; Lock guard(path); if (!guard) return false;
        Snapshot disk; if (!ReadSnapshot(path, disk)) return false;
        const auto journals = Journals(path);
        for (const auto& journal : journals) if (!Replay(journal, disk)) return false;
        const auto legacyJournals = Journals(path, true);
        for (const auto& journal : legacyJournals) if (!ReplayLegacy(journal, disk)) return false;
        // Refresh never discards this instance's unflushed events, except when
        // an explicit clear changed generation. Snapshot IDs make retries safe.
        const bool reset = bound_ && (!SamePath(path_, path) || generation_ != disk.generation);
        if (reset) pending_.clear();
        generation_ = disk.generation; path_ = path; bound_ = true; rows_ = disk.rows;
        for (auto& e : pending_) { if (e.generation.empty()) e.generation = generation_;
            if (e.generation == generation_ && e.seq > disk.seen[e.writer]) Apply(rows_, e); }
        return true;
    }
    bool Save(const std::string& path) {
        // Save is a transaction against this profile, never an implicit export.
        if (bound_ && !SamePath(path_, path)) return false;
        if (path.empty()) return false; Lock guard(path); if (!guard) return false;
        Snapshot disk; if (!ReadSnapshot(path, disk)) return false;
        if (bound_ && generation_ != disk.generation) pending_.clear();
        generation_ = disk.generation; path_ = path; bound_ = true;
        std::string journalData;
        for (auto& e : pending_) {
            if (e.generation.empty()) e.generation = generation_;
            if (e.generation == generation_) journalData += Encode(e);
        }
        if (!journalData.empty() && !DurableWrite(path + ".mjournal-" + writer_, journalData, true)) return false;
        const auto journals = Journals(path);
        for (const auto& journal : journals) if (!Replay(journal, disk)) return false;
        const auto legacyJournals = Journals(path, true);
        for (const auto& journal : legacyJournals) if (!ReplayLegacy(journal, disk)) return false;
        PruneRows(disk.rows);
        // A live writer can retry pending events after another process recovered
        // and deleted its journal. Keep its acknowledgement for this generation;
        // journal absence does not prove the writer has acknowledged the save.
        if (!AtomicWrite(path, Serialize(disk))) return false;
        // Failure to delete is safe: snapshot acknowledgements make replay idempotent.
        for (const auto& journal : journals) DeleteFileW(Wide(journal).c_str());
        for (const auto& journal : legacyJournals) DeleteFileW(Wide(journal).c_str());
        rows_ = std::move(disk.rows); pending_.clear(); return true;
    }
    bool Export(const std::string& destination) const {
        if (destination.empty() || (bound_ && SamePath(path_, destination))) return false;
        if (!bound_) {
            Snapshot snapshot; snapshot.generation = generation_; snapshot.rows = rows_;
            Lock output(destination); return output && AtomicWrite(destination, Serialize(snapshot));
        }
        Lock source(path_); if (!source) return false;
        Snapshot snapshot; if (!ReadSnapshot(path_, snapshot)) return false;
        for (const auto& journal : Journals(path_)) if (!Replay(journal, snapshot)) return false;
        for (const auto& journal : Journals(path_, true)) if (!ReplayLegacy(journal, snapshot)) return false;
        if (snapshot.generation == generation_) for (const auto& event : pending_)
            if ((event.generation.empty() || event.generation == generation_) && event.seq > snapshot.seen[event.writer])
                Apply(snapshot.rows, event);
        Lock output(destination); return output && AtomicWrite(destination, Serialize(snapshot));
    }
    // Settings import uses canonical fields, never overwrites an old full image.
    // Counts are merged by max (reimport is idempotent), while concurrent journal
    // deltas and sub-threshold default evidence are retained under the same lock.
    bool ImportMerge(const std::string& path, const std::vector<ImportRow>& incoming,
                     ImportResult* result = nullptr) {
        if (path.empty() || incoming.size() > 1000000) return false;
        for (const auto& row : incoming) {
            if (row.fields.size() != fields_ || row.count <= 0 || row.count > 1000000000LL || !std::isfinite(row.last)) return false;
            for (const auto& field : row.fields) if (!SafeField(field)) return false;
        }
        Lock guard(path); if (!guard) return false;
        Snapshot disk; if (!ReadSnapshot(path, disk)) return false;
        const auto journals = Journals(path);
        for (const auto& journal : journals) if (!Replay(journal, disk)) return false;
        const auto legacyJournals = Journals(path, true);
        for (const auto& journal : legacyJournals) if (!ReplayLegacy(journal, disk)) return false;
        ImportResult stats;
        for (const auto& row : disk.rows) if (row.second.Count() > 0) ++stats.before;
        const double now = Now();
        for (const auto& imported : incoming) {
            auto& row = disk.rows[Join(imported.fields)];
            row.strong = (std::max)(row.strong, imported.count - row.weak / 3);
            row.last = (std::max)(row.last, imported.last > 0 ? imported.last : now);
            if (row.strong) row.strongLast = (std::max)(row.strongLast, imported.last > 0 ? imported.last : now);
        }
        for (const auto& row : disk.rows) if (row.second.Count() > 0) ++stats.after;
        stats.added = stats.after - stats.before;
        if (!AtomicWrite(path, Serialize(disk))) return false;
        for (const auto& journal : journals) DeleteFileW(Wide(journal).c_str());
        for (const auto& journal : legacyJournals) DeleteFileW(Wide(journal).c_str());
        if (result) *result = stats;
        return true;
    }
    void Prune(double maxAgeDays, size_t maxCap) {
        SetPrune(maxAgeDays, maxCap); PruneRows(rows_);
    }
    bool Clear() {
        if (path_.empty()) { rows_.clear(); pending_.clear(); return true; }
        if (!ClearStoreFile(path_)) return false;
        return Load(path_);
    }
};
inline bool ImportMerge(const std::string& path, size_t fieldCount,
                        const std::vector<ImportRow>& rows, ImportResult* result = nullptr) {
    Store temporary(fieldCount); return temporary.ImportMerge(path, rows, result);
}
}} // namespace py::memory

