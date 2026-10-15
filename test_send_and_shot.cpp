#include <windows.h>
#include <stdio.h>
#include <string>

// 保存位图为 BMP 文件（最底层原生支持，零依赖，绝无报错）
void SaveHBitmapToBmp(HBITMAP hBitmap, HDC hDC, int width, int height, const wchar_t* filename) {
    BITMAPINFOHEADER bi = { 0 };
    bi.biSize = sizeof(BITMAPINFOHEADER);
    bi.biWidth = width;
    bi.biHeight = height;
    bi.biPlanes = 1;
    bi.biBitCount = 32;
    bi.biCompression = BI_RGB;

    DWORD dwBmpSize = ((width * 32 + 31) / 32) * 4 * height;
    BYTE* lpPixels = (BYTE*)malloc(dwBmpSize);
    GetDIBits(hDC, hBitmap, 0, height, lpPixels, (BITMAPINFO*)&bi, DIB_RGB_COLORS);

    BITMAPFILEHEADER bfh = { 0 };
    bfh.bfType = 0x4D42; // "BM"
    bfh.bfSize = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) + dwBmpSize;
    bfh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);

    FILE* fp = _wfopen(filename, L"wb");
    if (fp) {
        fwrite(&bfh, sizeof(BITMAPFILEHEADER), 1, fp);
        fwrite(&bi, sizeof(BITMAPINFOHEADER), 1, fp);
        fwrite(lpPixels, dwBmpSize, 1, fp);
        fclose(fp);
    }
    free(lpPixels);
}

int main(int argc, char** argv) {
    int style = 0;
    if (argc > 1) style = atoi(argv[1]);

    printf("Looking for MMfreeWebUICandClass...\n");
    HWND hWebUI = FindWindowW(L"MMfreeWebUICandClass", nullptr);
    if (!hWebUI) {
        printf("Not found! Launching MMfreeWebUI.exe...\n");
        STARTUPINFOW si = { sizeof(si) };
        PROCESS_INFORMATION pi = { 0 };
        wchar_t exe[] = L"C:\\Users\\24122\\AppData\\Local\\MMfreeIME\\MMfreeWebUI.exe";
        CreateProcessW(exe, nullptr, nullptr, nullptr, FALSE, 0, nullptr, L"C:\\Users\\24122\\AppData\\Local\\MMfreeIME", &si, &pi);
        for (int i = 0; i < 30 && !hWebUI; ++i) {
            Sleep(100);
            hWebUI = FindWindowW(L"MMfreeWebUICandClass", nullptr);
        }
        if (pi.hProcess) { CloseHandle(pi.hProcess); CloseHandle(pi.hThread); }
    }

    printf("HWND: %p\n", hWebUI);
    if (!hWebUI) {
        printf("Failed to find window!\n");
        return 1;
    }

    std::wstring jsonState = L"{"
        L"\"comp\":\"da'da'da'da\","
        L"\"items\":[\"大大大大大大大\",\"大大大大大大\",\"大大大大\",\"大大\",\"大大大大大大带\",\"大大大大大大\",\"大大大大大\"],"
        L"\"cur\":0,"
        L"\"page\":0,"
        L"\"pages\":9,"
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

    // 等待渲染刷新
    Sleep(1000);

    RECT rc;
    GetWindowRect(hWebUI, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    printf("Window Rect: (%ld, %ld, %ld, %ld), size: %dx%d\n", rc.left, rc.top, rc.right, rc.bottom, w, h);

    if (w > 10 && h > 10) {
        HDC hdcScreen = GetDC(NULL);
        HDC hdcMem = CreateCompatibleDC(hdcScreen);
        HBITMAP hBitmap = CreateCompatibleBitmap(hdcScreen, w, h);
        HGDIOBJ hOld = SelectObject(hdcMem, hBitmap);
        BitBlt(hdcMem, 0, 0, w, h, hdcScreen, rc.left, rc.top, SRCCOPY);
        SelectObject(hdcMem, hOld);

        wchar_t outBmp[MAX_PATH];
        swprintf_s(outBmp, L"C:\\Users\\24122\\.gemini\\antigravity\\brain\\66d8ea95-962e-44b9-aa15-9cbc4dc87666\\verify_webui_style_%d.bmp", style);
        SaveHBitmapToBmp(hBitmap, hdcMem, w, h, outBmp);
        printf("Saved screen to: %ls\n", outBmp);

        DeleteObject(hBitmap);
        DeleteDC(hdcMem);
        ReleaseDC(NULL, hdcScreen);
    }

    return 0;
}
