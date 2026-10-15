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

    py::SetUIStyle(py::UIStyle::NeoBrutalism);
    py::SetFontSize(29);
    py::SetThemeMode(py::ThemeMode::Light);

    py::CandSpec spec;
    spec.compose = "sa'da'si'fa'ran'guo";
    spec.items = { L"撒大司法然过", L"撒大司法然", L"撒大司法", L"撒大", L"撒", L"潵", L"洒" };
    spec.cur = 0;
    spec.page = 1;
    spec.pages = 7;

    HDC hdcScreen = GetDC(nullptr);
    RECT work = { 0, 0, 2560, 1600 };
    RECT caret = { 212, 600, 212, 620 };
    py::CandLayout L = py::CandLayoutFor(hdcScreen, spec, caret, work);
    ReleaseDC(nullptr, hdcScreen);

    std::cout << "Layout calculated: w=" << L.w << " h=" << L.h << " compW=" << L.compW << std::endl;
    for (size_t i = 0; i < L.itemX.size(); ++i) {
        std::cout << "  Item " << i + 1 << ": x=" << L.itemX[i] << " w=" << L.itemW[i] << std::endl;
    }

    // 绘制候选窗到 Bitmap
    Gdiplus::Bitmap bmp(L.w + 40, L.h + 40, PixelFormat32bppARGB);
    {
        Gdiplus::Graphics g(&bmp);
        g.Clear(Gdiplus::Color(255, 240, 240, 240)); // 浅灰背景模拟记事本画布

        // 调用 CandidateWindow 的离屏真实绘制
        py::CandidateWindow candWin;
        candWin.Show(nullptr, caret, spec);
        HWND hwnd = FindWindowW(L"MMfreeCandidateWindow", nullptr);
        if (hwnd) {
            // 通过 PrintWindow 捕获实际窗口内容
            HDC hdcBmp = g.GetHDC();
            PrintWindow(hwnd, hdcBmp, 2 /*PW_RENDERFULLCONTENT*/);
            g.ReleaseHDC(hdcBmp);
        }
        candWin.Hide();
    }

    CLSID pngClsid;
    GetEncoderClsid(L"image/png", &pngClsid);
    bmp.Save(L"test_cand_render.png", &pngClsid, nullptr);
    std::cout << "Saved rendering to test_cand_render.png" << std::endl;

    Gdiplus::GdiplusShutdown(token);
    return 0;
}
