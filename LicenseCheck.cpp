// LicenseCheck.cpp - 一机一码授权 L2（TIP 侧实现；与 license_lib.py 同口径）
// 依赖：bcrypt.lib（SHA-256 + ECDSA P-256 验签）、iphlpapi.lib（MAC）、advapi32.lib（注册表）
#include "LicenseCheck.h"

// 注意包含顺序：GetAdaptersAddresses/IP_ADAPTER_ADDRESSES 需要 winsock2 先于 windows.h
#include <winsock2.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "iphlpapi.lib")

namespace lic {

// ---- 内嵌公钥（base64，BCRYPT_ECCPUBLIC_BLOB；与项目根 license_pub.b64 同一把）----
static const char kPubKeyB64[] =
    "RUNTMSAAAACiBtfvYu0h7m+/XgOsxl6khWqyz+C6xJV6I2L+BhbICoGSJlllqEhcie/1+9tP4wHjz7M/j9dDAOG/ybCs8sH+";

static const char kMAGIC[] = "MMFL1";
static const int  kTrialDays = 14;
static const ULONGLONG kCacheMs = 5 * 60 * 1000;      // 5 分钟缓存

// ---------------- 小工具 ----------------
// base64 解码：**同时接受标准表与 urlsafe 表**（'+'/'-'→62，'/'/'_'→63）。
// 踩过的坑：公钥 base64 里带 '+' 和 '/'，早先只认 urlsafe 会把这两个字符过滤掉 → 解出的公钥是错的 → 验签必失败。
// 与 Python 侧 hashlib/urlsafe_b64decode 的行为对齐（Python 的 urlsafe_b64decode 同样能吃标准表字符）。
static std::string B64AnyDecode(const std::string& in)
{
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+' || c == '-') return 62;
        if (c == '/' || c == '_') return 63;
        return -1;                       // '=' 及空白：忽略
    };
    std::string out;
    int buf = 0, bits = 0;
    for (size_t i = 0; i < in.size(); ++i) {
        int v = val(in[i]);
        if (v < 0) continue;
        buf = (buf << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += (char)((buf >> bits) & 0xFF);
        }
    }
    return out;
}

static std::string RegStr(HKEY root, const wchar_t* sub, const wchar_t* name)
{
    wchar_t buf[512];
    DWORD len = sizeof(buf);
    DWORD type = 0;
    if (RegGetValueW(root, sub, name, RRF_RT_REG_SZ, &type, buf, &len) != ERROR_SUCCESS) return std::string();
    std::wstring w(buf);
    std::string out;
    for (size_t i = 0; i < w.size(); ++i) out += (char)(w[i] < 128 ? w[i] : '?');
    return out;
}

static long long RegDword(HKEY root, const wchar_t* sub, const wchar_t* name)
{
    DWORD v = 0, len = sizeof(v), type = 0;
    if (RegGetValueW(root, sub, name, RRF_RT_REG_DWORD, &type, &v, &len) != ERROR_SUCCESS) return 0;
    return (long long)v;
}

static bool Sha256(const std::string& data, unsigned char out[32])
{
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return false;
    DWORD objLen = 0, got = 0;
    BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen, sizeof(objLen), &got, 0);
    std::vector<unsigned char> obj(objLen ? objLen : 1);
    BCRYPT_HASH_HANDLE h = nullptr;
    bool ok = (BCryptCreateHash(alg, &h, obj.data(), objLen, nullptr, 0, 0) == 0);
    if (ok) {
        ok = (BCryptHashData(h, (PUCHAR)data.data(), (ULONG)data.size(), 0) == 0);
        if (ok) ok = (BCryptFinishHash(h, out, 32, 0) == 0);
        BCryptDestroyHash(h);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

static bool EcdsaVerify(const std::string& line, const std::string& sigB64)
{
    std::string pub = B64AnyDecode(kPubKeyB64);
    std::string sig = B64AnyDecode(sigB64);
    if (pub.empty() || sig.empty()) return false;
    unsigned char hash[32];
    if (!Sha256(line, hash)) return false;
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) != 0) return false;
    BCRYPT_KEY_HANDLE key = nullptr;
    NTSTATUS st = BCryptImportKeyPair(alg, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key,
                                      (PUCHAR)pub.data(), (ULONG)pub.size(), 0);
    bool ok = false;
    if (st == 0) {
        ok = (BCryptVerifySignature(key, nullptr, hash, 32,
                                    (PUCHAR)sig.data(), (ULONG)sig.size(), 0) == 0);
        BCryptDestroyKey(key);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

// ---------------- 机器码（四源；与 license_lib.py 的 _code_for 同口径）----------------
// MAC：与 license_lib.py 用**同一 API、同一规则**（GetAdaptersInfo；6 字节、非环回、取 Index 最小者），
// 保证两侧机器码逐字符一致（早先用 GetAdaptersAddresses 的顺序取第一个，会与 Python 侧选到不同网卡）。
static std::string MacAddr()
{
    ULONG size = 0;
    if (GetAdaptersInfo(nullptr, &size) != ERROR_BUFFER_OVERFLOW) return std::string();
    std::vector<unsigned char> buf(size);
    if (GetAdaptersInfo((IP_ADAPTER_INFO*)buf.data(), &size) != ERROR_SUCCESS) return std::string();
    DWORD bestIndex = 0xFFFFFFFF;
    unsigned char best[6] = { 0 };
    bool found = false;
    for (IP_ADAPTER_INFO* a = (IP_ADAPTER_INFO*)buf.data(); a != nullptr; a = a->Next) {
        if (a->AddressLength != 6) continue;
        if (a->Type == MIB_IF_TYPE_LOOPBACK) continue;
        if (!found || a->Index < bestIndex) {
            found = true;
            bestIndex = a->Index;
            memcpy(best, a->Address, 6);
        }
    }
    if (!found) return std::string();
    char out[16];
    sprintf_s(out, "%02X%02X%02X%02X%02X%02X", best[0], best[1], best[2], best[3], best[4], best[5]);
    return std::string(out);
}

static std::string VolumeSerial()
{
    DWORD serial = 0;
    if (!GetVolumeInformationW(L"C:\\", nullptr, 0, &serial, nullptr, nullptr, nullptr, 0))
        return std::string();
    char out[16];
    sprintf_s(out, "%08X", (unsigned)serial);
    return std::string(out);
}

static std::string CpuSignature()
{
    std::string name = RegStr(HKEY_LOCAL_MACHINE,
                              L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                              L"ProcessorNameString");
    // 与 Python 侧一致：name.strip() + "|" + os.cpu_count()
    size_t b = name.find_first_not_of(" \t\r\n");
    size_t e = name.find_last_not_of(" \t\r\n");
    if (b == std::string::npos) name = "";
    else name = name.substr(b, e - b + 1);
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    char buf[16];
    sprintf_s(buf, "%u", (unsigned)si.dwNumberOfProcessors);
    return name + "|" + buf;
}

static const char kB32[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

static std::string CodeFor(const std::vector<std::string>& keys)
{
    std::string guid = RegStr(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid");
    std::string src[4];
    // 键名 = cpu / guid / mac / vol（与 Python sorted() 后顺序一致）
    std::string names[4] = { "cpu", "guid", "mac", "vol" };
    std::string vals[4] = { CpuSignature(), guid, MacAddr(), VolumeSerial() };
    std::vector<std::string> sortedKeys = keys;
    std::sort(sortedKeys.begin(), sortedKeys.end());
    std::string joined;
    for (size_t i = 0; i < sortedKeys.size(); ++i) {
        std::string v;
        for (int k = 0; k < 4; ++k) if (names[k] == sortedKeys[i]) v = vals[k];
        if (i) joined += "|";
        joined += sortedKeys[i] + "=" + v;
    }
    unsigned char h[32];
    if (!Sha256(joined, h)) return std::string();
    // 与 Python 的 `int.from_bytes(h[:16],'big') >> (5*(20-1-i)) & 31` **逐位等价**：
    // 取的是这 128 位的**低 100 位**（bit 99..0），每 5 位一组、从高到低出 20 个字符。
    // （早先按"高 100 位"实现，导致两侧码不同：C++ PSBQ-… vs Python QA53-…。）
    char raw[24];
    for (int i = 0; i < 20; ++i) {
        int base = 95 - 5 * i;                    // 该组 5 位里**最低**的那一位（= 右移位数）
        int v = 0;
        for (int b = 0; b < 5; ++b) {
            int pos = base + (4 - b);             // 从高到低取：base+4 … base（等价 >> base & 31）
            int byteIdx = 15 - pos / 8;           // pos=0 指向最后一个字节的最低位
            int bitIdx = pos % 8;
            v = (v << 1) | ((h[byteIdx] >> bitIdx) & 1);
        }
        raw[i] = kB32[v];
    }
    std::string out;
    for (int g = 0; g < 5; ++g) {
        if (g) out += "-";
        out.append(raw + g * 4, 4);
    }
    return out;
}

static std::vector<std::string> Candidates()
{
    const char* all[4] = { "cpu", "guid", "mac", "vol" };
    std::vector<std::string> out;
    out.push_back(CodeFor(std::vector<std::string>(all, all + 4)));
    for (int drop = 0; drop < 4; ++drop) {
        std::vector<std::string> sub;
        for (int i = 0; i < 4; ++i) if (i != drop) sub.push_back(all[i]);
        out.push_back(CodeFor(sub));
    }
    return out;
}

void MachineCode(char out[32])
{
    std::string c = CodeFor(std::vector<std::string>{ "cpu", "guid", "mac", "vol" });
    strncpy_s(out, 32, c.c_str(), _TRUNCATE);        // 码长 24 字符（5 组 4 + 4 个 '-'）+ NUL
}

std::string Sha256Hex(const std::string& text)
{
    unsigned char h[32];
    if (!Sha256(text, h)) return std::string();
    char buf[65];
    for (int i = 0; i < 32; ++i) sprintf_s(buf + i * 2, 3, "%02x", (unsigned)h[i]);
    buf[64] = 0;
    return std::string(buf);
}

void Sources(char cpu[256], char guid[64], char mac[32], char vol[32])
{
    strncpy_s(cpu, 256, CpuSignature().c_str(), _TRUNCATE);
    strncpy_s(guid, 64, RegStr(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid").c_str(), _TRUNCATE);
    strncpy_s(mac, 32, MacAddr().c_str(), _TRUNCATE);
    strncpy_s(vol, 32, VolumeSerial().c_str(), _TRUNCATE);
}

// ---------------- 试用（file + 注册表 取最大）----------------
static std::wstring JoinDirFile(const std::wstring& dir, const wchar_t* file)
{
    if (dir.empty()) return std::wstring(file);
    const wchar_t last = dir.back();
    if (last == L'\\' || last == L'/') return dir + file;
    return dir + L"\\" + file;
}

static long long FirstRunEpoch(const std::wstring& dir)
{
    long long a = 0, b = 0;
    std::ifstream f(JoinDirFile(dir, L"first_run.txt"));
    if (f) {
        std::string line;
        std::getline(f, line);
        a = _strtoi64(line.c_str(), nullptr, 10);
    }
    b = RegDword(HKEY_CURRENT_USER, L"Software\\MMfreeIME", L"FirstRunEpoch");
    return (a > b) ? a : b;
}

// ---------------- 主入口 ----------------
static bool LoadLicenseText(const std::wstring& dir, std::string* text)
{
    std::ifstream f(JoinDirFile(dir, L"license.dat"));
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    *text = ss.str();
    return !text->empty();
}

static void WriteState(const std::wstring& dir, const Result& r)
{
    std::ofstream f(JoinDirFile(dir, L"license_state.txt"), std::ios::trunc);
    if (!f) return;
    f << "ok=" << (r.ok ? 1 : 0) << "\n";
    f << "state=" << r.state << "\n";
    f << "reason=" << r.reason << "\n";
    f << "machine=" << r.machine << "\n";
    f << "days_left=" << r.daysLeft << "\n";
    f << "ts=" << (long long)time(nullptr) << "\n";
}

bool CheckNow(const std::wstring& dllDir, Result* out)
{
    if (out == nullptr) return false;
    ZeroMemory(out, sizeof(Result));
    MachineCode(out->machine);
    out->state[0] = 'n'; strcpy_s(out->state, "none");

    std::string text;
    if (!LoadLicenseText(dllDir, &text)) {
        long long first = FirstRunEpoch(dllDir);
        long long now = (long long)time(nullptr);
        if (first <= 0) first = now;                                  // 首次运行：从这次算起
        if (first > now) first = now;                                 // 锚点在未来（时钟偏差/被改）：夹到当前，**不许延长试用**
        double usedDays = (double)(now - first) / 86400.0;
        double left = (double)kTrialDays - usedDays;
        if (left > 0) {
            int d = (int)(left + 0.999);                    // 向上取整：不到一天也显示 1 天
            if (d < 1) d = 1;
            strcpy_s(out->state, "trial");
            sprintf_s(out->reason, "试用中（剩余 %d 天）", d);   // 与 daysLeft 同口径（早先一个 %.0f、一个 ceil，读数差 1）
            out->daysLeft = d;
            out->ok = true;
        } else {
            strcpy_s(out->state, "expired");
            sprintf_s(out->reason, "试用已到期（%d 天）", kTrialDays);
            out->ok = false;
        }
        WriteState(dllDir, *out);
        return out->ok;
    }

    // 取首行 + 签名行
    std::vector<std::string> lines;
    {
        std::stringstream ss(text);
        std::string l;
        while (std::getline(ss, l)) {
            while (!l.empty() && (l.back() == '\r' || l.back() == '\n' || l.back() == ' ')) l.pop_back();
            size_t b = l.find_first_not_of(" \t");
            if (b == std::string::npos) continue;
            lines.push_back(l.substr(b));
        }
    }
    // 注意：kMAGIC = "MMFL1"（5 字符）；比较长度必须也是 5（写成 6 会因长度不等恒判不等，实测踩过）
    if (lines.size() < 2 || lines[0].compare(0, 5, kMAGIC) != 0) {
        strcpy_s(out->state, "invalid");
        strcpy_s(out->reason, "license.dat 格式不符（缺 MMFL1 首行/签名行）");
        WriteState(dllDir, *out);
        return false;
    }
    const std::string& line = lines[0];
    const std::string& sig = lines[1];

    // 字段
    std::vector<std::string> f;
    {
        size_t pos = 0;
        while (pos <= line.size()) {
            size_t bar = line.find('|', pos);
            if (bar == std::string::npos) { f.push_back(line.substr(pos)); break; }
            f.push_back(line.substr(pos, bar - pos));
            pos = bar + 1;
        }
    }
    if (f.size() != 7) {
        strcpy_s(out->state, "invalid");
        strcpy_s(out->reason, "license.dat 字段数不符");
        WriteState(dllDir, *out);
        return false;
    }
    long long expires = _strtoi64(f[4].c_str(), nullptr, 10);

    if (!EcdsaVerify(line, sig)) {
        strcpy_s(out->state, "invalid");
        strcpy_s(out->reason, "验签失败（文件被改或非本发码端签发）");
        WriteState(dllDir, *out);
        return false;
    }
    std::vector<std::string> cands = Candidates();
    bool match = false;
    for (size_t i = 0; i < cands.size(); ++i) if (cands[i] == f[1]) { match = true; break; }
    if (!match) {
        strcpy_s(out->state, "invalid");
        sprintf_s(out->reason, "机器码不符（license=%s）", f[1].c_str());
        WriteState(dllDir, *out);
        return false;
    }
    if (expires != 0 && (long long)time(nullptr) > expires) {
        strcpy_s(out->state, "expired");
        sprintf_s(out->reason, "已过期（到期 %s）", f[4].c_str());
        WriteState(dllDir, *out);
        return false;
    }
    strcpy_s(out->state, "activated");
    strcpy_s(out->reason, "OK");
    out->expiresAt = expires;
    out->daysLeft = (expires == 0) ? 0 : (int)((expires - (long long)time(nullptr)) / 86400);
    out->ok = true;
    WriteState(dllDir, *out);
    return true;
}

bool FeaturesAllowed(const std::wstring& dllDir, Result* out)
{
    static ULONGLONG lastTick = 0;
    static Result cached;
    ULONGLONG now = GetTickCount64();
    if (lastTick != 0 && now - lastTick < kCacheMs) {
        if (out) *out = cached;
        return cached.ok;
    }
    Result r;
    bool ok = CheckNow(dllDir, &r);
    cached = r;
    lastTick = now;
    if (out) *out = r;
    return ok;
}

}   // namespace lic
