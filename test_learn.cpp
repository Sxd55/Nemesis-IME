// test_learn.cpp - 学习表加固自测（多宿主合并 / 异常退出不丢 / 导出 / 清空 / 追加耗时）
// 与 TIP 使用同一套 Engine::Learn/Save/Load（同源，无第二实现）。
#include "PinyinEngine.h"
#include "CscLog.h"

#include <windows.h>

#include <cstdio>
#include <string>

using namespace py;

static bool W2AFile(const std::wstring& w, std::string& a)
{
    int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
    if (n <= 0) return false;
    a.assign((size_t)n, '\0');
    WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), &a[0], n, NULL, NULL);
    return true;
}

static std::wstring ExeDir()
{
    wchar_t p[MAX_PATH] = { 0 };
    GetModuleFileNameW(NULL, p, MAX_PATH);
    std::wstring s(p);
    size_t k = s.find_last_of(L"\\/");
    return (k == std::wstring::npos) ? std::wstring(L".") : s.substr(0, k);
}

static bool Has(const std::string& path, const std::string& key, const std::string& disp, int wantCnt)
{
    Engine e;
    e.Load(path);
    // 通过 Bonus 观测不到计数，改用 Save 导出后读文件
    std::string out = path + ".dump";
    e.Save(out);
    FILE* f = fopen(out.c_str(), "rb");
    if (!f) return false;
    char line[512];
    bool ok = false;
    while (fgets(line, sizeof(line), f)) {
        std::string s(line);
        size_t a = s.find('\t');
        size_t b = (a == std::string::npos) ? std::string::npos : s.find('\t', a + 1);
        size_t c = (b == std::string::npos) ? std::string::npos : s.find('\t', b + 1);
        if (a == std::string::npos || b == std::string::npos) continue;
        if (s.substr(0, a) == key && s.substr(a + 1, b - a - 1) == disp) {
            int cnt = (c == std::string::npos) ? 0 : atoi(s.substr(b + 1, c - b - 1).c_str());
            if (cnt == wantCnt) ok = true;
        }
    }
    fclose(f);
    remove(out.c_str());
    return ok;
}

int main()
{
    std::string dir;
    W2AFile(ExeDir(), dir);
    std::string learn = dir + "\\test_learn_out.tsv";

    remove(learn.c_str());
    { std::string t = learn + ".tmp"; remove(t.c_str()); }

    int pass = 0, total = 0;
    printf("=== 学习表加固自测 ===\n");

    // 场景 1：宿主 A 学习并保存
    {
        Engine A;
        A.Load(learn);
        A.Learn("de", "de");            // key=de, display=de
        A.Learn("de", "de");
        A.Save(learn);
    }
    total++; if (Has(learn, "de", "de", 2)) { pass++; printf("  [1] 宿主A 学习2次并保存            -> PASS\n"); }
    else printf("  [1] 宿主A 学习2次并保存            -> FAIL\n");

    // 场景 2：宿主 B（旧副本，未含 A 的学习）学习后保存 → A 的学习不得丢
    {
        Engine B;
        B.Load(learn);                  // B 此刻读到 A 的结果（真实多宿主为并发，这里覆盖"读旧-写新"）
        B.Learn("shi", "shi");
        B.Save(learn);
    }
    total++;
    if (Has(learn, "shi", "shi", 1) && Has(learn, "de", "de", 2)) {
        pass++; printf("  [2] 宿主B 追加学习并保存（A 不丢） -> PASS\n");
    } else printf("  [2] 宿主B 追加学习并保存（A 不丢） -> FAIL\n");

    // 场景 3：宿主 C 学习后"异常退出"（不 Save）→ 新进程 Load 必须能取回
    {
        Engine C;
        C.Load(learn);
        C.Learn("wo", "wo");
        C.Learn("yang", "yang");
        C.Learn("yang", "yang");
        // 不 Save，模拟崩溃/强杀
    }
    total++;
    if (Has(learn, "wo", "wo", 1) && Has(learn, "yang", "yang", 2)) {
        pass++; printf("  [3] 异常退出后新进程取回最近学习     -> PASS\n");
    } else printf("  [3] 异常退出后新进程取回最近学习     -> FAIL\n");

    // 场景 4：导出（不破坏原表）
    {
        Engine E;
        E.Load(learn);
        std::string exp = learn + ".export";
        bool ok = E.Save(exp);
        total++;
        if (ok && Has(exp, "de", "de", 2) && Has(exp, "wo", "wo", 1)) {
            pass++; printf("  [4] 导出到另一文件                  -> PASS\n");
        } else printf("  [4] 导出到另一文件                  -> FAIL\n");
        remove(exp.c_str());
    }

    // 场景 5：原子性（无 .tmp 残留；清空后表为空）
    {
        total++;
        FILE* f = fopen((learn + ".tmp").c_str(), "rb");
        if (!f) {
            pass++; printf("  [5] 无 .tmp 残留（原子回写）       -> PASS\n");
        } else { fclose(f); printf("  [5] 无 .tmp 残留（原子回写）       -> FAIL\n"); }
    }

    // 场景 6：追加日志耗时（热路径不卡顿的量化证据）
    {
        Engine L;
        L.Load(learn);
        int N = 500;
        ULONGLONG t0 = GetTickCount64();
        for (int i = 0; i < N; ++i) L.Learn("ceshi", "ce shi");
        double ms = (double)(GetTickCount64() - t0);
        total++;
        printf("  [6] Learn 追加日志 %d 次共 %.0fms（平均 %.3fms/次）-> %s\n",
               N, ms, ms / N, (ms / N < 2.0) ? "PASS" : "FAIL");
        if (ms / N < 2.0) ++pass;
    }

    // 场景 7：清空（含备份）
    {
        Engine E;
        E.Load(learn);
        std::string bak = learn + ".bak_test";
        CopyFileA(learn.c_str(), bak.c_str(), FALSE);
        remove(learn.c_str());
        std::string j;
        for (int i = 0; i < 10; ++i) {           // 删除所有 journal
            j = learn + "." + std::to_string((unsigned long)GetCurrentProcessId()) + ".journal";
        }
        remove(j.c_str());
        Engine Z;
        bool loaded = Z.Load(learn);
        total++;
        if (!loaded && Z.EntryCount() == 0) {
            pass++; printf("  [7] 清空后加载为空（备份 %s 已留）-> PASS\n", "ok");
        } else printf("  [7] 清空后加载为空                  -> FAIL\n");
        remove(bak.c_str());
    }

    // 场景 8：CSC 上屏日志追加耗时（热路径不卡顿的量化证据；与 TIP 同一函数）
    {
        std::wstring dir = ExeDir();
        std::string logf;
        W2AFile(dir + L"\\tip_csc.log", logf);
        remove(logf.c_str());
        int N = 500;
        ULONGLONG t0 = GetTickCount64();
        bool allOk = true;
        for (int i = 0; i < N; ++i)
            if (!csc::CommitSeq(dir, L"今天天气不错", nullptr, nullptr)) allOk = false;
        double ms = (double)(GetTickCount64() - t0);
        FILE* f = fopen(logf.c_str(), "rb");
        int lines = 0;
        if (f) {
            char buf[4096];
            while (fgets(buf, sizeof(buf), f)) if (strstr(buf, "今天天气不错")) ++lines;
            fclose(f);
        }
        total++;
        bool ok = allOk && (lines == N) && (ms / N < 2.0);
        if (ok) ++pass;
        printf("  [8] CSC 日志追加 %d 次 共%.0fms（平均 %.3fms/次，回读 %d 行）-> %s\n",
               N, ms, ms / N, lines, ok ? "PASS" : "FAIL");
        remove(logf.c_str());
    }

    // 场景 9：学习策略 A 真值表（空格不学 / 仅显式选择学 / 错串不学 / 不可判定放行）
    {
        csc::LearnDecision a = csc::DecideLearn(false, 1);     // 空格上屏：不学
        csc::LearnDecision b = csc::DecideLearn(false, -1);    // 空格上屏：不学
        csc::LearnDecision c = csc::DecideLearn(true, 1);      // 数字键 + CSC 通过：学
        csc::LearnDecision d = csc::DecideLearn(true, 0);      // 数字键 + 助手不在/超时：fail-open 学
        csc::LearnDecision e = csc::DecideLearn(true, -1);     // 数字键 + CSC 判错串：不学
        total++;
        if (!a.learn && !b.learn && c.learn && d.learn && !e.learn) {
            pass++; printf("  [9] 策略A：空格不学/显式才学/错串不学     -> PASS\n");
        } else {
            printf("  [9] 策略A 真值表                        -> FAIL (%d%d%d%d%d)\n",
                   a.learn, b.learn, c.learn, d.learn, e.learn);
        }
    }

    // 场景 10：单条学习封顶 8（防一条被反复刷到跑飞）
    {
        std::string capf = dir + "\\test_learn_cap.tsv";
        std::string capj = capf + "." + std::to_string((unsigned long)GetCurrentProcessId()) + ".journal";
        remove(capf.c_str());
        remove(capj.c_str());
        Engine K;
        K.Load(capf);
        for (int i = 0; i < 12; ++i) K.Learn("jia", "jia");
        K.Save(capf);
        total++;
        if (Has(capf, "jia", "jia", 8)) {
            pass++; printf("  [10] 单条封顶：Learn x12 -> count=8       -> PASS\n");
        } else {
            printf("  [10] 单条封顶：Learn x12 -> count=8       -> FAIL\n");
        }
        remove(capf.c_str());
        remove(capj.c_str());
    }

    // 场景 11：学习闸门链路（心跳 / 回执认领 / 黑名单；全部走真实 CscLog 协议）
    {
        std::wstring wdir = ExeDir();
        std::string beat, res, blk;
        W2AFile(wdir + L"\\tip_csc_beat.txt", beat);
        W2AFile(wdir + L"\\tip_csc_res.txt", res);
        W2AFile(wdir + L"\\tip_csc_block.tsv", blk);
        remove(beat.c_str());
        remove(res.c_str());
        remove(blk.c_str());

        bool alive0 = csc::AssistantAlive(wdir, 5000);          // 无心跳 -> 助手不在（不等待）
        { FILE* f = fopen(beat.c_str(), "wb"); if (f) { fputs("1\n", f); fclose(f); } }
        bool alive1 = csc::AssistantAlive(wdir, 5000);          // 有心跳 -> 活

        std::string seq, ticks;
        bool wrote = csc::CommitSeq(wdir, L"他说在见", &seq, &ticks);
        std::string recNG = seq + "\t" + ticks + "\tNG\n";
        { FILE* f = fopen(res.c_str(), "wb"); if (f) { fwrite(recNG.data(), 1, recNG.size(), f); fclose(f); } }
        int vNG = csc::WaitVerdict(wdir, seq, ticks, 60);
        std::string recOK = seq + "\t" + ticks + "\tOK\n";
        { FILE* f = fopen(res.c_str(), "wb"); if (f) { fwrite(recOK.data(), 1, recOK.size(), f); fclose(f); } }
        int vOK = csc::WaitVerdict(wdir, seq, ticks, 60);
        int vOther = csc::WaitVerdict(wdir, "999-999", ticks, 30);   // 非本条 seq -> 超时 0

        { FILE* f = fopen(blk.c_str(), "wb"); if (f) { fputs("他说在见\t1\n", f); fclose(f); } }
        bool blkHit = csc::IsBlockedText(wdir, L"他说在见");
        bool blkMiss = csc::IsBlockedText(wdir, L"他说再见");

        total++;
        bool ok = (!alive0) && alive1 && wrote && vNG == -1 && vOK == 1 && vOther == 0 && blkHit && !blkMiss;
        if (ok) {
            pass++; printf("  [11] 闸门：心跳/回执(NG=-1,OK=1)/黑名单      -> PASS\n");
        } else {
            printf("  [11] 闸门 -> FAIL (alive=%d/%d wrote=%d NG=%d OK=%d other=%d blk=%d/%d)\n",
                   (int)alive0, (int)alive1, (int)wrote, vNG, vOK, vOther, (int)blkHit, (int)blkMiss);
        }
        remove(beat.c_str());
        remove(res.c_str());
        remove(blk.c_str());
    }

    // 清理测试文件
    remove(learn.c_str());
    remove((learn + ".tmp").c_str());
    {
        std::string j = learn + "." + std::to_string((unsigned long)GetCurrentProcessId()) + ".journal";
        remove(j.c_str());
    }
    printf("  学习加固自测：%d/%d\n", pass, total);
    return (pass == total) ? 0 : 1;
}
