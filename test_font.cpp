#include <windows.h>
#include <gdiplus.h>
#include <iostream>
#pragma comment(lib, "gdiplus.lib")

int main() {
    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, NULL);

    const wchar_t* testNames[] = {
        L"Microsoft YaHei UI",
        L"Microsoft YaHei",
        L"微软雅黑",
        L"Segoe UI",
        L"SimSun"
    };

    for (auto name : testNames) {
        Gdiplus::FontFamily fam(name);
        WCHAR famName[LF_FACESIZE] = {0};
        fam.GetFamilyName(famName);
        std::wcout << L"Query: " << name 
                   << L" | Available: " << fam.IsAvailable() 
                   << L" | FamilyName: " << famName << std::endl;

        Gdiplus::Font font(name, 20.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::FontFamily actualFam;
        font.GetFamily(&actualFam);
        WCHAR actualName[LF_FACESIZE] = {0};
        actualFam.GetFamilyName(actualName);
        std::wcout << L"  Font constructed with: " << name 
                   << L" -> Status: " << font.GetLastStatus()
                   << L" -> ActualFamily: " << actualName << std::endl;
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    return 0;
}
