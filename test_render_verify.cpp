#include "CandidateWindow.h"
#include <windows.h>
#include <gdiplus.h>
#include <iostream>
#include <vector>
#include <string>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

int GetEncoderClsid(const WCHAR* format, CLSID* pClsid) {
    UINT num = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&num, &size);
    if (size == 0) return -1;
    Gdiplus::ImageCodecInfo* pImageCodecInfo = (Gdiplus::ImageCodecInfo*)(malloc(size));
    if (pImageCodecInfo == NULL) return -1;
    Gdiplus::GetImageEncoders(num, size, pImageCodecInfo);
    for (UINT j = 0; j < num; ++j) {
        if (wcscmp(pImageCodecInfo[j].MimeType, format) == 0) {
            *pClsid = pImageCodecInfo[j].Clsid;
            free(pImageCodecInfo);
            return j;
        }
    }
    free(pImageCodecInfo);
    return -1;
}

int main() {
    ULONG_PTR token;
    Gdiplus::GdiplusStartupInput gsi;
    Gdiplus::GdiplusStartup(&token, &gsi, nullptr);

    // 重点测试图1同款场景: s -> 1是 2说 3上 4三 5时 6四 7十
    py::CandSpec spec;
    spec.compose = "s";
    spec.items = { L"是", L"说", L"上", L"三", L"时", L"四", L"十" };
    spec.cur = 0;
    spec.page = 1;
    spec.pages = 10;

    py::UIStyle styles[] = {
        py::UIStyle::BorderBeam,
        py::UIStyle::Raycast,
        py::UIStyle::Linear,
        py::UIStyle::Spotlight,
        py::UIStyle::Aura,
        py::UIStyle::Fluent,
        py::UIStyle::LiquidGlass,
        py::UIStyle::NeoBrutalism,
        py::UIStyle::RetroCRT,
        py::UIStyle::Muji,
        py::UIStyle::Neumorphism
    };
    const wchar_t* styleNames[] = {
        L"0_borderbeam",
        L"1_raycast",
        L"2_linear",
        L"3_spotlight",
        L"4_aura",
        L"5_fluent",
        L"6_liquidglass",
        L"7_neobrutalism",
        L"8_retrocrt",
        L"9_muji",
        L"10_neumorphism"
    };

    for (int s = 0; s < 11; ++s) {
        for (int m = 0; m < 2; ++m) {
            bool dark = (m == 1);
            py::SetUIStyle(styles[s]);
            py::SetFontSize(20);
            py::SetThemeMode(dark ? py::ThemeMode::Dark : py::ThemeMode::Light);

            HDC hdcScreen = GetDC(nullptr);
            RECT work = { 0, 0, 2560, 1600 };
            RECT caret = { 212, 600, 212, 620 };
            py::CandLayout L = py::CandLayoutFor(hdcScreen, spec, caret, work);
            ReleaseDC(nullptr, hdcScreen);

            std::wcout << L"[" << styleNames[s] << (dark ? L"_dark] " : L"_light] ")
                       << L"dpiScale=" << L.dpiScale
                       << L" w=" << L.w << L" h=" << L.h
                       << L" slotH=" << L.slotH
                       << L" compW=" << L.compW << std::endl;

            py::SetAnimEnabled(false); // 截图验证直接抓取 100% 收敛目标态
            py::CandidateWindow candWin;
            candWin.Show(nullptr, caret, spec);
            HWND hwnd = FindWindowW(L"MMfreeCandidateWindow", nullptr);
            if (hwnd) {
                MSG msg;
                for (int p = 0; p < 10; ++p) {
                    while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
                        TranslateMessage(&msg);
                        DispatchMessage(&msg);
                    }
                    Sleep(2);
                }
                RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);

                Gdiplus::Bitmap bmp(L.w + 20, L.h + 20, PixelFormat32bppARGB);
                {
                    Gdiplus::Graphics g(&bmp);
                    g.Clear(dark ? Gdiplus::Color(255, 15, 17, 23) : Gdiplus::Color(255, 243, 244, 246));

                    HDC hdcBmp = g.GetHDC();
                    PrintWindow(hwnd, hdcBmp, 2 /*PW_RENDERFULLCONTENT*/);
                    g.ReleaseHDC(hdcBmp);
                }

                CLSID pngClsid;
                GetEncoderClsid(L"image/png", &pngClsid);
                std::wstring outName = std::wstring(L"verify_compact_") + styleNames[s] + (dark ? L"_dark.png" : L"_light.png");
                bmp.Save(outName.c_str(), &pngClsid, nullptr);
                std::wcout << L"  -> Saved " << outName << std::endl;
            }
            candWin.Hide();
        }
    }

    Gdiplus::GdiplusShutdown(token);
    return 0;
}
