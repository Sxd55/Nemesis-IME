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

int main() {
    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, NULL);

    // 设置为用户配置：Style = NeoBrutalism (7), 浅色模式
    py::SetUIStyle(py::UIStyle::NeoBrutalism);
    py::SetThemeMode(py::ThemeMode::Light);
    py::SetFontSize(29);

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

    std::cout << "Layout calculated: w=" << layout.w << ", h=" << layout.h 
              << ", itemX.size=" << layout.itemX.size() << std::endl;
    for (size_t i = 0; i < layout.itemX.size(); ++i) {
        std::cout << "  Item " << i << ": x=" << layout.itemX[i] 
                  << ", w=" << layout.itemW[i] << std::endl;
    }

    // 接下来我们需要调用实际窗口或者仿真窗口的 Paint
    // 我们可以创建一个隐藏的 CandidateWindow 并触发 _Paint 抓取 DC！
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

        // 发送 WM_PRINTCLIENT 或者直接 PrintWindow
        PrintWindow(hwnd, memDC, PW_CLIENTONLY);

        Gdiplus::Bitmap bmp(hBmp, NULL);
        CLSID pngClsid;
        GetEncoderClsid(L"image/png", &pngClsid);
        bmp.Save(L"actual_render.png", &pngClsid, NULL);

        SelectObject(memDC, old);
        DeleteObject(hBmp);
        DeleteDC(memDC);
        ReleaseDC(hwnd, hdcWin);
        std::cout << "Saved actual_render.png (" << w << "x" << h << ")" << std::endl;
    } else {
        std::cout << "Failed to find window!" << std::endl;
    }

    win.Hide();
    Gdiplus::GdiplusShutdown(gdiplusToken);
    return 0;
}
