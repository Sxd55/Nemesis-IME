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
#include <functional>
#include <iomanip>
#include <map>
#include <set>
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
    if (std::getline(input, line)) {
        auto f = Split(line); if (f.size() == 3 && f[0] == "#mnemosyne" && (f[1] == "2" || f[1] == "3" || f[1] == "4") && SafeField(f[2])) return f[2];
    }
    return "legacy";
}
// Does not load learned text. Keep the empty generation snapshot rather than
// DeleteFile(): an already-running application must not resurrect old memory.
inline bool ClearStoreFile(const std::string& path) {
    if (path.empty()) return false; Lock guard(path); if (!guard) return false;
    return AtomicWrite(path, "#mnemosyne\t3\t" + UniqueId() + "\n");
}

struct Row {
    long long strong = 0, weak = 0; double last = 0, strongLast = 0;
    int Count() const { return (int)(std::min)(1000000000LL, strong + weak / 3); }
};
// Receipts are local capabilities, never a text-history log. Retention is
// bounded; a compacted/forgotten receipt expires instead of deducting a peer.
struct Receipt {
    std::string generation, revision, writer, id, key;
    bool Valid() const { return !id.empty(); }
};
struct Event {
    std::string generation, writer, key, revision = "0", target;
    long long seq = 0, strong = 0, weak = 0; double last = 0;
    bool undo = false, legacy = false;
    std::string Id() const { return writer + ":" + std::to_string(seq); }
};
struct Contribution { std::string key, revision, writer; long long strong = 0, weak = 0; double last = 0; };
struct Snapshot {
    std::string generation = "legacy";
    std::map<std::string, Row> rows, baseline;
    std::map<std::string, long long> seen;
    std::map<std::string, std::string> revisions;
    std::map<std::string, std::string> rules;
    std::map<std::string, Contribution> contributions;
};
struct Entry {
    std::vector<std::string> fields; std::string revision;
    long long strong = 0, weak = 0; int count = 0; double last = 0, strongLast = 0;
};
struct ImportRow { std::vector<std::string> fields; long long count = 1; double last = 0; };
struct ImportResult { size_t before = 0, after = 0, added = 0; };

class Store {
    size_t fields_;
    std::string path_, writer_ = UniqueId(); long long seq_ = 0;
    bool bound_ = false;
    Snapshot view_;
    std::vector<Event> pending_;
    double maxAgeDays_ = 60.0; size_t maxCap_ = 5000;
    // Value copies may be saved by an I/O worker. Only a successful save whose
    // original revision is still current may be adopted on the owner thread.
    // Record/Undo deliberately keep this serial so typing during that save is
    // replayed from the owner's pending list rather than overwritten.
    uint64_t refreshSerial_ = 0, savedFromSerial_ = 0;
    bool savedSnapshot_ = false;
    uint64_t ioBaseSerial_ = 0; bool ioSnapshot_ = false;
    static constexpr size_t ReceiptLimit = 4096;
    static std::string Reading(const std::string& value) {
        std::string out; bool separator = false;
        for (unsigned char c : value) {
            if (c == ' ' || c == '\t' || c == '\'') { separator = !out.empty(); continue; }
            if (separator) { out += ' '; separator = false; }
            out += (char)(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c);
        }
        return out;
    }
    static std::string Initials(const std::string& value, bool full) {
        std::istringstream input(Reading(value)); std::string token, out;
        while (input >> token) {
            if (!out.empty()) out += ' ';
            out += token.substr(0, full && token.size() > 1 && token[1] == 'h'
                && (token[0] == 'z' || token[0] == 'c' || token[0] == 's') ? 2 : 1);
        }
        return out;
    }
    static bool ValidRule(const std::string& kind, const std::vector<std::string>& fields) {
        if ((kind == "parse" && fields.size() != 1) || ((kind == "word" || kind == "right") && fields.size() != 2)
            || (kind != "parse" && kind != "word" && kind != "right")) return false;
        for (const auto& field : fields) if (!SafeField(field)) return false;
        return !Reading(fields[0]).empty();
    }
    static bool Matches(const std::string& ruleKey, const std::string& key) {
        const auto rule = Split(ruleKey), f = Split(key); if (rule.empty()) return false;
        if (rule[0] == "parse" && rule.size() == 2 && f.size() == 2) return Reading(f[1]) == rule[1];
        if (rule[0] == "right" && rule.size() == 3 && f.size() == 3) return Reading(f[1]) == rule[1] && f[2] == rule[2];
        if (rule[0] == "word" && rule.size() == 3 && f.size() == 2 && f[1] == rule[2]) {
            const auto py = Reading(f[0]);
            return py == rule[1] || py == Initials(rule[1], false) || py == Initials(rule[1], true);
        }
        return false;
    }
    static std::string Revision(const Snapshot& s, const std::string& key) {
        const auto i = s.revisions.find(key); std::string revision = i == s.revisions.end() ? "0" : i->second;
        for (const auto& rule : s.rules) if (Matches(rule.first, key)) revision += "|" + rule.second;
        return revision;
    }
    static std::string EntryVersion(const Snapshot& s, const std::string& key) {
        // The UI confirmation token also detects learning since its last read,
        // not only a prior delete. It is separate from the stable event epoch.
        std::ostringstream out; out << s.generation << '\t' << Revision(s, key) << '\t' << key << std::setprecision(17);
        const auto row = s.rows.find(key);
        if (row != s.rows.end()) out << '\t' << row->second.strong << '\t' << row->second.weak << '\t' << row->second.last << '\t' << row->second.strongLast;
        return Revision(s, key) + ":" + std::to_string(Checksum(out.str()));
    }
    static void Add(Row& row, long long strong, long long weak, double last) {
        row.strong = Bounded(row.strong + strong); row.weak = Bounded(row.weak + weak);
        if (strong > 0 || weak > 0) row.last = (std::max)(row.last, last);
        if (strong > 0) row.strongLast = (std::max)(row.strongLast, last);
        if (!row.strong) row.strongLast = 0;
    }
    static void RebuildKey(Snapshot& s, const std::string& key) {
        Row row; const auto base = s.baseline.find(key); if (base != s.baseline.end()) row = base->second;
        const auto rev = Revision(s, key);
        for (const auto& pair : s.contributions) {
            const auto& c = pair.second; if (c.key == key && c.revision == rev) Add(row, c.strong, c.weak, c.last);
        }
        if (row.strong || row.weak) s.rows[key] = row; else s.rows.erase(key);
    }
    static void Rebuild(Snapshot& s) {
        s.rows = s.baseline;
        for (const auto& pair : s.contributions) {
            const auto& c = pair.second;
            if (c.revision == Revision(s, c.key)) Add(s.rows[c.key], c.strong, c.weak, c.last);
        }
        for (auto i = s.rows.begin(); i != s.rows.end();) {
            if (!i->second.strong && !i->second.weak) i = s.rows.erase(i); else ++i;
        }
    }
    static void Apply(Snapshot& s, const Event& e) {
        if (e.revision != Revision(s, e.key)) return;
        if (e.legacy) { Add(s.baseline[e.key], e.strong, e.weak, e.last); RebuildKey(s, e.key); return; }
        if (e.undo) {
            const auto found = s.contributions.find(e.target);
            if (found == s.contributions.end() || found->second.key != e.key || found->second.writer != e.writer
                || found->second.revision != e.revision) return;
            s.contributions.erase(found); RebuildKey(s, e.key); return;
        }
        if (e.strong < 0 || e.weak < 0) {
            // Pre-receipt journals are migration-only. They have no exact
            // capability; never manufacture a revocable receipt for them.
            auto& base = s.baseline[e.key]; Add(base, e.strong, e.weak, e.last); RebuildKey(s, e.key); return;
        }
        if (!e.strong && !e.weak) return;
        if (!s.contributions.emplace(e.Id(), Contribution{ e.key, e.revision, e.writer, e.strong, e.weak, e.last }).second) return;
        Add(s.rows[e.key], e.strong, e.weak, e.last);
    }
    static void Compact(Snapshot& s) {
        if (s.contributions.size() <= ReceiptLimit) return;
        std::vector<std::pair<double, std::string>> ordered;
        for (const auto& c : s.contributions) ordered.emplace_back(c.second.last, c.first);
        std::sort(ordered.begin(), ordered.end());
        for (size_t i = 0, n = ordered.size() - ReceiptLimit; i < n; ++i) {
            auto found = s.contributions.find(ordered[i].second); const auto c = found->second;
            if (c.revision == Revision(s, c.key)) Add(s.baseline[c.key], c.strong, c.weak, c.last);
            s.contributions.erase(found);
        }
    }
    bool ReadSnapshot(const std::string& path, Snapshot& s) const {
        std::ifstream input{std::filesystem::u8path(path)};
        if (!input) return GetFileAttributesW(Wide(path).c_str()) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND;
        std::string line; bool modern = false, receipts = false;
        while (std::getline(input, line)) {
            if (line.size() > 65536) return false; auto f = Split(line);
            if (!f.empty() && f[0] == "#mnemosyne") {
                if (f.size() != 3 || (f[1] != "2" && f[1] != "3" && f[1] != "4") || !SafeField(f[2])) return false;
                s.generation = f[2]; modern = true; continue;
            }
            if (modern && f.size() == 2 && f[0] == "#receipts" && f[1] == "1") { receipts = true; continue; }
            if (modern && f.size() == 3 && f[0] == "#seen") {
                long long seq = 0; if (SafeField(f[1]) && Number(f[2], seq) && seq > 0) s.seen[f[1]] = seq; continue;
            }
            if (modern && f.size() == fields_ + 2 && f[0] == "#rev") {
                bool valid = SafeField(f[1]); for (size_t i = 2; i < f.size(); ++i) valid = valid && SafeField(f[i]);
                if (valid) s.revisions[Join(f, 2)] = f[1]; continue;
            }
            if (modern && f.size() >= 4 && f[0] == "#rule") {
                std::vector<std::string> values(f.begin() + 3, f.end());
                if (!SafeField(f[1]) || !ValidRule(f[2], values)) return false;
                values[0] = Reading(values[0]); s.rules[f[2] + "\t" + Join(values)] = f[1]; continue;
            }
            if (modern && f.size() == fields_ + 7 && f[0] == "#ev") {
                Contribution c; long long strong = 0, weak = 0;
                bool valid = SafeField(f[1]) && SafeField(f[2]) && SafeField(f[3]) && Number(f[4], strong)
                    && Number(f[5], weak) && Timestamp(f[6], c.last) && ((strong == 1 && weak == 0) || (strong == 0 && weak == 1));
                for (size_t i = 7; i < f.size(); ++i) valid = valid && SafeField(f[i]);
                if (valid) { c.writer = f[2]; c.revision = f[3]; c.strong = strong; c.weak = weak; c.key = Join(f, 7); s.contributions[f[1]] = c; }
                continue;
            }
            if (modern && (f[0] == "#row" || f[0] == "#base") && (f.size() == fields_ + 4 || f.size() == fields_ + 5)) {
                Row row; if (!Number(f[fields_ + 1], row.strong) || !Number(f[fields_ + 2], row.weak)) continue;
                bool valid = true; for (size_t i = 1; i <= fields_; ++i) valid = valid && SafeField(f[i]);
                if (!valid || !Timestamp(f[fields_ + 3], row.last)) continue;
                row.strong = Bounded(row.strong); row.weak = Bounded(row.weak); row.strongLast = row.strong ? row.last : 0;
                if (f.size() == fields_ + 5 && !Timestamp(f[fields_ + 4], row.strongLast)) continue;
                (f[0] == "#base" ? s.baseline : s.rows)[Join(f, 1, fields_ + 1)] = row; continue;
            }
            if (modern || line.empty() || line[0] == '#' || f.size() < fields_) continue;
            bool valid = true; for (size_t i = 0; i < fields_; ++i) valid = valid && SafeField(f[i]); if (!valid) continue;
            Row row; row.strong = 1; row.last = (double)time(nullptr);
            if (f.size() > fields_) { long long count = 1; if (Number(f[fields_], count)) row.strong = Bounded(count); }
            if (f.size() > fields_ + 1 && !Timestamp(f[fields_ + 1], row.last)) continue;
            auto& old = s.rows[Join(f, 0, fields_)]; old.strong = (std::max)(old.strong, row.strong);
            old.last = (std::max)(old.last, row.last); old.strongLast = (std::max)(old.strongLast, row.strong ? row.last : 0);
        }
        if (!receipts) { s.baseline = s.rows; s.contributions.clear(); }
        Rebuild(s); return !input.bad();
    }
    static std::string Encode(const Event& e) {
        std::ostringstream out; out << "E3\t" << e.generation << '\t' << e.writer << '\t' << e.seq << '\t'
            << (e.undo ? "u" : "a") << '\t' << e.revision << '\t' << (e.target.empty() ? "-" : e.target) << '\t'
            << e.strong << '\t' << e.weak << '\t' << std::setprecision(17) << e.last << '\t' << e.key;
        const auto body = out.str(); return "\n" + body + '\t' + std::to_string(Checksum(body)) + "\n";
    }
    std::vector<std::string> Journals(const std::string& path, bool legacy = false) const {
        std::vector<std::string> result; WIN32_FIND_DATAW fd{};
        HANDLE h = FindFirstFileW(Wide(path + (legacy ? ".*.journal" : ".mjournal-*")).c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return result; auto parent = std::filesystem::u8path(path).parent_path();
        do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) result.push_back((parent / fd.cFileName).u8string()); }
        while (FindNextFileW(h, &fd)); FindClose(h); return result;
    }
    bool ReplayLegacy(const std::string& path, Snapshot& s) const {
        if (s.generation != "legacy" || fields_ != 2) return true;
        HANDLE h = CreateFileW(Wide(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return false;
        BY_HANDLE_FILE_INFORMATION info{}; bool identity = GetFileInformationByHandle(h, &info) != 0; CloseHandle(h); if (!identity) return false;
        const std::string writer = "legacy-" + std::to_string(info.dwVolumeSerialNumber) + "-" + std::to_string(info.nFileIndexHigh)
            + "-" + std::to_string(info.nFileIndexLow) + "-" + std::to_string(info.ftCreationTime.dwHighDateTime) + "-" + std::to_string(info.ftCreationTime.dwLowDateTime);
        std::ifstream input{std::filesystem::u8path(path)}; if (!input) return false; std::string line; long long seq = 0;
        while (std::getline(input, line)) {
            ++seq; if (input.eof()) break; if (line.empty() || line.size() > 65536 || seq <= s.seen[writer]) continue;
            auto f = Split(line); if (f.size() != 2 || !SafeField(f[0]) || !SafeField(f[1])) continue;
            const auto key = Join(f);
            if (Revision(s, key) == "0") Add(s.baseline[key], 1, 0, Now()); s.seen[writer] = seq;
        }
        Rebuild(s); return !input.bad();
    }
    bool Replay(const std::string& path, Snapshot& s) const {
        std::ifstream input{std::filesystem::u8path(path)}; if (!input) return false; std::string line;
        while (std::getline(input, line)) {
            if (line.empty() || line.size() > 65536) continue;
            auto end = line.rfind('\t'); if (end == std::string::npos) continue; const auto body = line.substr(0, end);
            if (line.substr(end + 1) != std::to_string(Checksum(body))) continue;
            auto f = Split(body); Event e;
            if (f.size() == fields_ + 10 && f[0] == "E3") {
                e.generation = f[1]; e.writer = f[2]; e.revision = f[5]; e.target = f[6]; e.key = Join(f, 10);
                if (!Number(f[3], e.seq) || (f[4] != "a" && f[4] != "u") || !SafeField(e.revision) || !SafeField(e.target)
                    || !Number(f[7], e.strong) || !Number(f[8], e.weak) || !Timestamp(f[9], e.last)) continue;
                e.undo = f[4] == "u";
                if (e.undo ? (e.strong != 0 || e.weak != 0) : !((e.strong == 1 && !e.weak) || (e.weak == 1 && !e.strong))) continue;
            } else if (f.size() == fields_ + 6) {
                e.legacy = true;
                e.generation = f[0]; e.writer = f[1]; e.key = Join(f, 6);
                if (!Number(f[2], e.seq) || !Number(f[3], e.strong) || !Number(f[4], e.weak) || !Timestamp(f[5], e.last)
                    || (e.strong != 0 && e.weak != 0) || e.strong < -1 || e.strong > 1 || e.weak < -1 || e.weak > 1 || (!e.strong && !e.weak)) continue;
            } else continue;
            bool valid = SafeField(e.generation) && SafeField(e.writer) && e.seq > 0;
            for (const auto& field : Split(e.key)) valid = valid && SafeField(field);
            if (!valid || e.generation != s.generation || e.seq <= s.seen[e.writer]) continue;
            Apply(s, e); s.seen[e.writer] = e.seq;
        }
        return !input.bad();
    }
    static std::string Serialize(const Snapshot& s) {
        std::ostringstream out; out << "#mnemosyne\t" << (s.rules.empty() ? 3 : 4) << '\t' << s.generation << "\n#receipts\t1\n" << std::setprecision(17);
        for (const auto& seen : s.seen) out << "#seen\t" << seen.first << '\t' << seen.second << '\n';
        for (const auto& revision : s.revisions) out << "#rev\t" << revision.second << '\t' << revision.first << '\n';
        for (const auto& rule : s.rules) out << "#rule\t" << rule.second << '\t' << rule.first << '\n';
        const auto rows = [&](const char* tag, const std::map<std::string, Row>& source) {
            for (const auto& pair : source) { const auto& r = pair.second;
                out << tag << '\t' << pair.first << '\t' << r.strong << '\t' << r.weak << '\t' << r.last << '\t' << r.strongLast << '\n'; }
        };
        rows("#base", s.baseline);
        for (const auto& pair : s.contributions) { const auto& c = pair.second;
            out << "#ev\t" << pair.first << '\t' << c.writer << '\t' << c.revision << '\t' << c.strong << '\t' << c.weak << '\t' << c.last << '\t' << c.key << '\n'; }
        rows("#row", s.rows);
        for (const auto& pair : s.rows) if (pair.second.Count()) out << pair.first << '\t' << pair.second.Count() << '\t' << pair.second.last << '\n';
        return out.str();
    }
    void PruneRows(Snapshot& s) const {
        const double oldest = (double)time(nullptr) - maxAgeDays_ * 86400.0; std::set<std::string> remove;
        for (const auto& row : s.rows) if (row.second.Count() <= 1 && row.second.last < oldest) remove.insert(row.first);
        std::vector<std::pair<std::string, Row>> ranked;
        for (const auto& row : s.rows) if (!remove.count(row.first)) ranked.push_back(row);
        std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
            // Capacity must preserve the same deliberate corrections preferred
            // by candidate ranking. Repeated accepts of an old default cannot
            // evict a newer correction or refresh its deliberate-selection clock.
            const bool aDeliberate = a.second.strong > 0, bDeliberate = b.second.strong > 0;
            if (aDeliberate != bDeliberate) return aDeliberate;
            if (aDeliberate && a.second.strongLast != b.second.strongLast) return a.second.strongLast > b.second.strongLast;
            if (a.second.Count() != b.second.Count()) return a.second.Count() > b.second.Count();
            return a.second.last != b.second.last ? a.second.last > b.second.last : a.first < b.first;
        });
        for (size_t i = maxCap_; i < ranked.size(); ++i) remove.insert(ranked[i].first);
        for (const auto& key : remove) { s.rows.erase(key); s.baseline.erase(key); }
        for (auto i = s.contributions.begin(); i != s.contributions.end();) {
            if (remove.count(i->second.key)) i = s.contributions.erase(i); else ++i;
        }
    }
    bool ReadMerged(const std::string& path, Snapshot& s, std::vector<std::string>* modern = nullptr, std::vector<std::string>* legacy = nullptr) const {
        if (!ReadSnapshot(path, s)) return false;
        const auto j = Journals(path), old = Journals(path, true);
        for (const auto& p : j) if (!Replay(p, s)) return false;
        for (const auto& p : old) if (!ReplayLegacy(p, s)) return false;
        if (modern) *modern = j; if (legacy) *legacy = old; return true;
    }
    static void RemoveJournals(const std::vector<std::string>& modern, const std::vector<std::string>& legacy) {
        for (const auto& j : modern) DeleteFileW(Wide(j).c_str()); for (const auto& j : legacy) DeleteFileW(Wide(j).c_str());
    }
    void Reconcile(Snapshot disk, const std::string& path) {
        const bool reset = bound_ && (!SamePath(path_, path) || view_.generation != disk.generation);
        if (reset) pending_.clear();
        for (auto i = pending_.begin(); i != pending_.end();) {
            if (i->generation.empty()) i->generation = disk.generation;
            if (i->generation != disk.generation || i->revision != Revision(disk, i->key)) i = pending_.erase(i);
            else { if (i->seq > disk.seen[i->writer]) Apply(disk, *i); ++i; }
        }
        view_ = std::move(disk); path_ = path; bound_ = true;
    }
public:
    explicit Store(size_t fields = 2, size_t maxCap = 5000) : fields_(fields), maxCap_(maxCap) {}
    Store CopyForIO() const {
        Store result = *this;
        result.ioBaseSerial_ = refreshSerial_; result.ioSnapshot_ = true;
        result.savedSnapshot_ = false;
        return result;
    }
    const std::map<std::string, Row>& Rows() const { return view_.rows; }
    void SetPrune(double days, size_t cap) {
        if (maxAgeDays_ != days || maxCap_ != cap) { ++refreshSerial_; savedSnapshot_ = false; }
        maxAgeDays_ = days; maxCap_ = cap;
    }
    int Pending() const { return (int)(std::min)(pending_.size(), static_cast<size_t>(INT_MAX)); }
    const Row* Find(const std::vector<std::string>& fields) const {
        auto i = view_.rows.find(Join(fields)); return i == view_.rows.end() ? nullptr : &i->second;
    }
    Receipt RecordWithReceipt(const std::vector<std::string>& fields, bool explicitSelection = true) {
        if (fields.size() != fields_) return {}; for (const auto& field : fields) if (!SafeField(field)) return {};
        Event e; e.generation = bound_ ? view_.generation : ""; e.writer = writer_; e.seq = ++seq_; e.key = Join(fields);
        e.revision = Revision(view_, e.key); e.strong = explicitSelection ? 1 : 0; e.weak = explicitSelection ? 0 : 1; e.last = Now();
        Apply(view_, e); pending_.push_back(e); return { e.generation, e.revision, e.writer, e.Id(), e.key };
    }
    bool CanUndoReceipt(const Receipt& receipt) const {
        if (!receipt.Valid() || receipt.writer != writer_ || (!receipt.generation.empty() && receipt.generation != view_.generation)
            || receipt.revision != Revision(view_, receipt.key)) return false;
        const auto i = view_.contributions.find(receipt.id);
        return i != view_.contributions.end() && i->second.key == receipt.key && i->second.writer == receipt.writer && i->second.revision == receipt.revision;
    }
    bool UndoReceipt(const Receipt& receipt) {
        if (!CanUndoReceipt(receipt)) return false;
        Event e; e.generation = bound_ ? view_.generation : ""; e.writer = writer_; e.seq = ++seq_; e.key = receipt.key;
        e.revision = receipt.revision; e.target = receipt.id; e.undo = true; e.last = Now();
        Apply(view_, e); pending_.push_back(e); return true;
    }
    // Compatibility only: invert this instance's newest still-active matching
    // event. A legacy caller can never subtract another application's evidence.
    bool Record(const std::vector<std::string>& fields, bool explicitSelection = true, int delta = 1) {
        if (delta == 1) return RecordWithReceipt(fields, explicitSelection).Valid();
        if (delta != -1 || fields.size() != fields_) return false; const auto key = Join(fields);
        std::string newest; double time = -1;
        for (const auto& pair : view_.contributions) {
            const auto& c = pair.second; if (c.key == key && c.writer == writer_ && (explicitSelection ? c.strong : c.weak) && c.last >= time) {
                newest = pair.first; time = c.last;
            }
        }
        return !newest.empty() && UndoReceipt({ bound_ ? view_.generation : "", Revision(view_, key), writer_, newest, key });
    }
    bool Load(const std::string& path) {
        const auto sourceSerial = refreshSerial_++; savedSnapshot_ = false;
        if (path.empty()) return false; Lock guard(path); if (!guard) return false;
        Snapshot disk; if (!ReadMerged(path, disk)) return false; Reconcile(std::move(disk), path);
        savedFromSerial_ = ioSnapshot_ ? ioBaseSerial_ : sourceSerial;
        savedSnapshot_ = true; return true;
    }
    bool Save(const std::string& path) {
        const auto sourceSerial = refreshSerial_++;
        savedSnapshot_ = false;
        if (path.empty() || (bound_ && !SamePath(path_, path))) return false; Lock guard(path); if (!guard) return false;
        Snapshot disk; if (!ReadSnapshot(path, disk)) return false;
        if (bound_ && view_.generation != disk.generation) pending_.clear();
        std::string journal;
        for (auto& e : pending_) { if (e.generation.empty()) e.generation = disk.generation;
            if (e.generation == disk.generation && e.revision == Revision(disk, e.key)) journal += Encode(e); }
        if (!journal.empty() && !DurableWrite(path + ".mjournal-" + writer_, journal, true)) return false;
        const auto modern = Journals(path), legacy = Journals(path, true);
        for (const auto& j : modern) if (!Replay(j, disk)) return false;
        for (const auto& j : legacy) if (!ReplayLegacy(j, disk)) return false;
        PruneRows(disk); Compact(disk);
        if (!AtomicWrite(path, Serialize(disk))) return false;
        RemoveJournals(modern, legacy); view_ = std::move(disk); path_ = path; bound_ = true; pending_.clear();
        savedFromSerial_ = ioSnapshot_ ? ioBaseSerial_ : sourceSerial;
        savedSnapshot_ = true; return true;
    }
    // No filesystem calls and no shared mutable storage. Invoke only on the
    // owner thread once the worker has stopped accessing its value copy.
    // A refresh/clear/prune/save since CopyForIO rejects this result; the owner
    // can schedule a new save instead. Successful Load-only refreshes are also
    // accepted without forcing another write. Failed I/O is never adopted.
    bool AdoptSavedSnapshot(const Store& saved) {
        if (!saved.savedSnapshot_ || saved.fields_ != fields_ || saved.writer_ != writer_
            || saved.savedFromSerial_ != refreshSerial_ || !saved.bound_
            || (bound_ && !SamePath(path_, saved.path_))) return false;
        const auto ack = saved.view_.seen.find(writer_);
        if (ack != saved.view_.seen.end()) {
            pending_.erase(std::remove_if(pending_.begin(), pending_.end(), [&](const Event& e) {
                return e.writer == writer_ && e.seq <= ack->second;
            }), pending_.end());
        }
        Reconcile(saved.view_, saved.path_);
        ++refreshSerial_; savedSnapshot_ = false;
        return true;
    }
    bool Export(const std::string& destination) const {
        if (destination.empty() || (bound_ && SamePath(path_, destination))) return false;
        Snapshot s;
        if (!bound_) s = view_;
        else { Lock source(path_); if (!source || !ReadMerged(path_, s)) return false;
            if (s.generation == view_.generation) for (auto e : pending_) {
                if (e.generation.empty()) e.generation = s.generation;
                if (e.generation == s.generation && e.seq > s.seen[e.writer]) Apply(s, e);
            }
        }
        Compact(s); Lock output(destination); return output && AtomicWrite(destination, Serialize(s));
    }
    bool ImportMerge(const std::string& path, const std::vector<ImportRow>& incoming, ImportResult* result = nullptr) {
        if (path.empty() || incoming.size() > 1000000) return false;
        for (const auto& row : incoming) {
            if (row.fields.size() != fields_ || row.count <= 0 || row.count > 1000000000LL || !std::isfinite(row.last)) return false;
            for (const auto& field : row.fields) if (!SafeField(field)) return false;
        }
        Lock guard(path); if (!guard) return false; Snapshot s; std::vector<std::string> modern, legacy;
        if (!ReadMerged(path, s, &modern, &legacy)) return false; ImportResult stats;
        for (const auto& row : s.rows) if (row.second.Count() > 0) ++stats.before;
        const double now = Now();
        for (const auto& imported : incoming) {
            const auto key = Join(imported.fields); const auto row = s.rows[key]; const auto t = imported.last > 0 ? imported.last : now;
            const auto extra = (std::max)(0LL, imported.count - row.Count());
            auto& base = s.baseline[key]; Add(base, extra, 0, t);
            // Reimport must not move ranking recency when it adds no evidence.
            RebuildKey(s, key);
        }
        for (const auto& row : s.rows) if (row.second.Count() > 0) ++stats.after;
        stats.added = stats.after - stats.before; Compact(s);
        if (!AtomicWrite(path, Serialize(s))) return false; RemoveJournals(modern, legacy); if (result) *result = stats; return true;
    }
    bool ReadEntries(const std::string& path, std::vector<Entry>& out, const std::string& query = "", size_t offset = 0,
                     size_t limit = 100, size_t* total = nullptr) const {
        if (path.empty()) return false; Lock guard(path); if (!guard) return false; Snapshot s;
        if (!ReadMerged(path, s)) return false; std::vector<Entry> matches;
        const auto searchable = [](const std::string& value) {
            std::string out;
            for (unsigned char c : value) {
                if (c == ' ' || c == '\t' || c == '\'') continue;
                out += (char)(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c);
            }
            return out;
        };
        const auto needle = searchable(query);
        for (const auto& pair : s.rows) {
            bool match = needle.empty();
            for (const auto& field : Split(pair.first)) if (searchable(field).find(needle) != std::string::npos) match = true;
            if (!match) continue; const auto& r = pair.second;
            matches.push_back({ Split(pair.first), EntryVersion(s, pair.first), r.strong, r.weak, r.Count(), r.last, r.strongLast });
        }
        std::sort(matches.begin(), matches.end(), [](const Entry& a, const Entry& b) {
            if (a.strongLast != b.strongLast) return a.strongLast > b.strongLast;
            if (a.count != b.count) return a.count > b.count; return a.fields < b.fields;
        });
        if (total) *total = matches.size(); out.clear(); limit = (std::min)(limit, size_t(5000));
        for (size_t i = (std::min)(offset, matches.size()); i < matches.size() && out.size() < limit; ++i) out.push_back(std::move(matches[i]));
        return true;
    }
    bool ForgetFile(const std::string& path, const std::vector<std::string>& fields, const std::string& expectedRevision = "") const {
        if (path.empty() || fields.size() != fields_) return false;
        for (const auto& f : fields) if (!SafeField(f)) return false; Lock guard(path); if (!guard) return false;
        Snapshot s; std::vector<std::string> modern, legacy; if (!ReadMerged(path, s, &modern, &legacy)) return false;
        const auto key = Join(fields); if (!expectedRevision.empty() && EntryVersion(s, key) != expectedRevision) return false;
        s.revisions[key] = UniqueId(); s.rows.erase(key); s.baseline.erase(key);
        for (auto i = s.contributions.begin(); i != s.contributions.end();) {
            if (i->second.key == key) i = s.contributions.erase(i); else ++i;
        }
        Compact(s); if (!AtomicWrite(path, Serialize(s))) return false; RemoveJournals(modern, legacy); return true;
    }
    // A field-family epoch also covers keys which exist only in another
    // application's unflushed memory (e.g. a new raw spelling or left context).
    // Preparation runs after the selected word ETag is validated, while its lock
    // remains held. Related files can report partial results before this word is
    // removed, so the user can retry a failed multi-channel operation.
    bool ForgetMatchingFile(const std::string& path, const std::string& kind, std::vector<std::string> values,
                            const std::vector<std::string>& expectedFields = {}, const std::string& expectedRevision = "",
                            const std::function<bool()>& prepare = {}) const {
        if (path.empty() || !ValidRule(kind, values) || (kind == "right" ? fields_ != 3 : fields_ != 2)) return false;
        if (!expectedFields.empty()) {
            if (expectedFields.size() != fields_) return false;
            for (const auto& f : expectedFields) if (!SafeField(f)) return false;
        }
        values[0] = Reading(values[0]); const auto ruleKey = kind + "\t" + Join(values);
        Lock guard(path); if (!guard) return false;
        Snapshot s; std::vector<std::string> modern, legacy; if (!ReadMerged(path, s, &modern, &legacy)) return false;
        if (!expectedRevision.empty() && (expectedFields.empty() || EntryVersion(s, Join(expectedFields)) != expectedRevision)) return false;
        if (prepare && !prepare()) return false;
        s.rules[ruleKey] = UniqueId();
        for (auto i = s.rows.begin(); i != s.rows.end();) { if (Matches(ruleKey, i->first)) i = s.rows.erase(i); else ++i; }
        for (auto i = s.baseline.begin(); i != s.baseline.end();) { if (Matches(ruleKey, i->first)) i = s.baseline.erase(i); else ++i; }
        for (auto i = s.contributions.begin(); i != s.contributions.end();) {
            if (Matches(ruleKey, i->second.key)) i = s.contributions.erase(i); else ++i;
        }
        Compact(s); if (!AtomicWrite(path, Serialize(s))) return false;
        RemoveJournals(modern, legacy); return true;
    }
    void Prune(double days, size_t cap) { ++refreshSerial_; savedSnapshot_ = false; SetPrune(days, cap); PruneRows(view_); }
    bool Clear() {
        ++refreshSerial_; savedSnapshot_ = false;
        if (path_.empty()) { view_ = Snapshot{}; pending_.clear(); return true; }
        if (!ClearStoreFile(path_)) return false; return Load(path_);
    }
};
inline bool ImportMerge(const std::string& path, size_t fields, const std::vector<ImportRow>& rows, ImportResult* result = nullptr) {
    Store temporary(fields); return temporary.ImportMerge(path, rows, result);
}
inline bool ReadEntries(const std::string& path, size_t fields, std::vector<Entry>& out, const std::string& query = "",
                        size_t offset = 0, size_t limit = 100, size_t* total = nullptr) {
    Store temporary(fields); return temporary.ReadEntries(path, out, query, offset, limit, total);
}
inline bool ForgetFile(const std::string& path, size_t fieldCount, const std::vector<std::string>& fields, const std::string& expectedRevision = "") {
    Store temporary(fieldCount); return temporary.ForgetFile(path, fields, expectedRevision);
}
}} // namespace py::memory
