#include <windows.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <iostream>
#include "CandidateWindow.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

int GetEncoderClsid(const WCHAR* format, CLSID* pClsid) {
    UINT num = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&num, &size);
    if (size == 0) return -1;
    Gdiplus::ImageCodecInfo* pImageCodecInfo = (Gdiplus::ImageCodecInfo*)(malloc(size));
    if (!pImageCodecInfo) return -1;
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

void CaptureStyle(py::UIStyle style, bool dark, const std::wstring& outFilename) {
    py::SetUIStyle(style);
    py::SetThemeMode(dark ? py::ThemeMode::Dark : py::ThemeMode::Light);
    py::SetFontSize(25);
    py::SetAnimEnabled(false); // 静态模式准确抓取激活卡片

    py::CandSpec spec;
    spec.compose = "a'si'da'wu";
    spec.items = { L"阿斯大雾", L"阿斯", L"啊四大我", L"啊四大", L"啊", L"阿", L"嘎" };
    spec.cur = 0;
    spec.page = 1;
    spec.pages = 2;

    HDC screenDC = GetDC(NULL);
    RECT caret = { 200, 200, 200, 230 };
    RECT work = { 0, 0, 1920, 1080 };
    py::CandLayout layout = py::CandLayoutFor(screenDC, spec, caret, work);
    ReleaseDC(NULL, screenDC);

    py::CandidateWindow win;
    win.Show(NULL, caret, spec);
    HWND hwnd = FindWindowW(L"MMfreeCandidateWindow", NULL);
    if (hwnd) {
        RECT rc;
        GetClientRect(hwnd, &rc);
        int w = rc.right, h = rc.bottom;
        HDC hdcWin = GetDC(hwnd);
        HDC memDC = CreateCompatibleDC(hdcWin);
        HBITMAP hBmp = CreateCompatibleBitmap(hdcWin, w, h);
        HGDIOBJ old = SelectObject(memDC, hBmp);

        PrintWindow(hwnd, memDC, PW_CLIENTONLY);

        Gdiplus::Bitmap bmp(hBmp, NULL);
        CLSID pngClsid;
        GetEncoderClsid(L"image/png", &pngClsid);
        bmp.Save(outFilename.c_str(), &pngClsid, NULL);

        SelectObject(memDC, old);
        DeleteObject(hBmp);
        DeleteDC(memDC);
        ReleaseDC(hwnd, hdcWin);
        std::wcout << L"Saved " << outFilename << L" (" << w << L"x" << h << L")" << std::endl;
    }
    win.Hide();
}

int main() {
    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, NULL);

    CaptureStyle(py::UIStyle::BorderBeam, false, L"preview_0_borderbeam_light.png");
    CaptureStyle(py::UIStyle::BorderBeam, true, L"preview_0_borderbeam_dark.png");
    CaptureStyle(py::UIStyle::Raycast, false, L"preview_1_raycast_light.png");
    CaptureStyle(py::UIStyle::Raycast, true, L"preview_1_raycast_dark.png");
    CaptureStyle(py::UIStyle::Linear, false, L"preview_2_linear_light.png");
    CaptureStyle(py::UIStyle::Spotlight, false, L"preview_3_spotlight_light.png");
    CaptureStyle(py::UIStyle::NeoBrutalism, false, L"preview_7_neobrutalism_light.png");
    CaptureStyle(py::UIStyle::NeoBrutalism, true, L"preview_7_neobrutalism_dark.png");

    Gdiplus::GdiplusShutdown(gdiplusToken);
    return 0;
}
