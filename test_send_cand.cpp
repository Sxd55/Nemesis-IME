#include <windows.h>
#include <ole2.h>
#include <gdiplus.h>
#include <stdio.h>
#include <string>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")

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

int main(int argc, char** argv) {
    HWND hWebUI = FindWindowW(L"MMfreeWebUICandClass", nullptr);
    printf("FindWindowW: %p\n", hWebUI);
    if (!hWebUI) {
        printf("MMfreeWebUI window not found!\n");
        return 1;
    }

    int style = 0; // 默认 0 号极光巡航
    if (argc > 1) style = atoi(argv[1]);

    std::wstring jsonState = L"{"
        L"\"comp\":\"fan'hao\","
        L"\"items\":[\"番号\",\"fh\",\"Fh\",\"法号\",\"放号\",\"房号\",\"发好\"],"
        L"\"cur\":0,"
        L"\"page\":0,"
        L"\"pages\":15,"
        L"\"style\":" + std::to_wstring(style) + L","
        L"\"dark\":false,"
        L"\"fontSize\":14,"
        L"\"noIndex\":false"
        L"}";

    int caretX = 300;
    int caretY = 300;
    int sugW = 280;
    int sugH = 34;

    std::wstring payload = std::to_wstring(caretX) + L"|" +
                          std::to_wstring(caretY) + L"|" +
                          std::to_wstring(sugW) + L"|" +
                          std::to_wstring(sugH) + L"|" +
                          jsonState;

    COPYDATASTRUCT cds;
    cds.dwData = 1; // SHOW
    cds.cbData = (DWORD)((payload.size() + 1) * sizeof(wchar_t));
    cds.lpData = (void*)payload.c_str();
    LRESULT lr = SendMessageW(hWebUI, WM_COPYDATA, 0, (LPARAM)&cds);
    printf("SendMessage WM_COPYDATA returned: %Id\n", lr);

    // 等待 800ms 让 WebView2 渲染完成
    Sleep(800);

    // 获取窗口在屏幕上的实际位置和大小
    RECT rc;
    GetWindowRect(hWebUI, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    printf("Window Rect: (%ld, %ld, %ld, %ld), size: %dx%d\n", rc.left, rc.top, rc.right, rc.bottom, w, h);

    // 截屏抓取该区域
    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken = 0;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, NULL);

    HDC hdcScreen = GetDC(NULL);
    HDC hdcMem = CreateCompatibleDC(hdcScreen);
    HBITMAP hBitmap = CreateCompatibleBitmap(hdcScreen, w, h);
    HGDIOBJ hOld = SelectObject(hdcMem, hBitmap);
    BitBlt(hdcMem, 0, 0, w, h, hdcScreen, rc.left, rc.top, SRCCOPY);
    SelectObject(hdcMem, hOld);

    Gdiplus::Bitmap bmp(hBitmap, NULL);
    CLSID clsid;
    GetEncoderClsid(L"image/png", &clsid);

    wchar_t outPath[MAX_PATH];
    swprintf_s(outPath, L"C:\\Users\\24122\\.gemini\\antigravity\\brain\\66d8ea95-962e-44b9-aa15-9cbc4dc87666\\verify_webui_style_%d.png", style);
    bmp.Save(outPath, &clsid, NULL);
    printf("Saved screenshot to: %ls\n", outPath);

    DeleteObject(hBitmap);
    DeleteDC(hdcMem);
    ReleaseDC(NULL, hdcScreen);
    Gdiplus::GdiplusShutdown(gdiplusToken);

    return 0;
}
