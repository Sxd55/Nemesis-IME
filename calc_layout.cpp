#include <windows.h>
#include <stdio.h>
#include <string>
#include <vector>

// Forward declare CandLayoutFor
namespace py {
    struct CandSpec {
        std::string compose;
        std::vector<std::wstring> items;
        int cur = 0;
        int page = 1;
        int pages = 14;
        bool noIndex = false;
        bool staleNotice = false;
    };
    struct CandLayout {
        float dpiScale = 1.0f;
        int w = 0;
        int h = 0;
    };
    CandLayout CandLayoutFor(HDC hdc, const CandSpec& spec, const RECT& caret, const RECT& work);
}

int main() {
    HDC hdc = GetDC(nullptr);
    RECT work = { 0, 0, 2560, 1440 };
    RECT caret = { 100, 100, 100, 120 };
    py::CandSpec spec;
    spec.compose = "sidada";
    spec.items = { L"死大大", L"死", L"四大带", L"四大", L"四大但", L"四", L"寺" };
    spec.cur = 0;
    spec.page = 1;
    spec.pages = 14;

    py::CandLayout L = py::CandLayoutFor(hdc, spec, caret, work);
    ReleaseDC(nullptr, hdc);

    printf("DPI: %.2f, GDI _layout.w = %d, _layout.h = %d\n", L.dpiScale, L.w, L.h);
    return 0;
}
