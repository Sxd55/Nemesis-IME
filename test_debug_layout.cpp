#include <windows.h>
#include <stdio.h>
#include <gdiplus.h>
#include <string>
#include <vector>

#pragma comment(lib, "gdiplus.lib")

#include "CandidateWindow.h"

int main() {
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    Gdiplus::GdiplusStartup(&token, &input, nullptr);

    py::CandSpec spec;
    spec.compose = "sa'da'si'fa'ran'guo";
    spec.items = {
        L"撒大司法然",
        L"撒大司法然",
        L"撒大司法",
        L"撒大",
        L"撒大司法让",
        L"撒",
        L"撒大司法让"
    };
    spec.cur = 0;
    spec.page = 1;
    spec.pages = 2;

    HDC hdc = GetDC(nullptr);
    RECT caret = { 100, 100, 100, 120 };
    RECT work = { 0, 0, 1920, 1080 };

    py::CandLayout L = py::CandLayoutFor(hdc, spec, caret, work);

    printf("Layout w=%d h=%d\n", L.w, L.h);
    printf("compX=%d compW=%d\n", L.compX, L.compW);
    printf("hintX=%d hintY=%d\n", L.hintX, L.hintY);
    for (size_t i = 0; i < L.itemX.size(); ++i) {
        printf("item[%zu]: X=%d W=%d, next_gap=%d\n",
            i, L.itemX[i], L.itemW[i],
            (i + 1 < L.itemX.size()) ? (L.itemX[i+1] - L.itemX[i]) : 0);
    }

    ReleaseDC(nullptr, hdc);
    Gdiplus::GdiplusShutdown(token);
    return 0;
}
