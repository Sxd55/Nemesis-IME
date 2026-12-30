// 仅内存渲染原生设置界面（A 极光玉白默认 + B 极光静曜）与 16 套内嵌透明缩略图门禁校验，不改动真实配置或安装目录。
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../approved-settings-native.h"
#include "../build-version.h"
#include <cassert>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>
#include <vector>

namespace {

// 校验单张内嵌缩略图必须具备 Alpha 通道、四角透明且无任何纯白角/实心底边
void VerifyEmbeddedThumbnail(int id) {
    auto* image = mnsettings::Asset(id);
    assert(image && image->GetLastStatus() == Gdiplus::Ok);
    const UINT w = image->GetWidth();
    const UINT h = image->GetHeight();
    assert(w > 300 && h > 40);

    // 门禁 1：必须带 Alpha 通道（杜绝 24bpp RGB 无透明 PNG）
    const Gdiplus::PixelFormat pf = image->GetPixelFormat();
    if ((pf & PixelFormatAlpha) == 0) {
        std::cerr << "FAIL: preset-" << id << " missing Alpha channel (PixelFormat=0x"
                  << std::hex << pf << std::dec << ")\n";
        assert(false);
    }

    // 门禁 2：四个顶点必须透明（alpha <= 8）
    const UINT corners[4][2] = {{0, 0}, {w - 1, 0}, {0, h - 1}, {w - 1, h - 1}};
    for (const auto& pt : corners) {
        Gdiplus::Color c;
        assert(image->GetPixel(pt[0], pt[1], &c) == Gdiplus::Ok);
        if (c.GetAlpha() > 8) {
            std::cerr << "FAIL: preset-" << id << " corner (" << pt[0] << "," << pt[1]
                      << ") not transparent: RGBA(" << int(c.GetR()) << "," << int(c.GetG())
                      << "," << int(c.GetB()) << "," << int(c.GetAlpha()) << ")\n";
            assert(false);
        }
    }

    // 门禁 3：四角 4x4 区域内严禁不透明纯白角与实心底框
    for (UINT cy : {0u, h - 4u}) {
        for (UINT cx : {0u, w - 4u}) {
            for (UINT dy = 0; dy < 4; ++dy) {
                for (UINT dx = 0; dx < 4; ++dx) {
                    Gdiplus::Color c;
                    assert(image->GetPixel(cx + dx, cy + dy, &c) == Gdiplus::Ok);
                    const bool isOpaqueWhite = c.GetAlpha() >= 200 && c.GetR() >= 240 && c.GetG() >= 240 && c.GetB() >= 240;
                    const bool isOpaqueSolid = c.GetAlpha() >= 200;
                    if (isOpaqueWhite || isOpaqueSolid) {
                        std::cerr << "FAIL: preset-" << id << " corner box (" << (cx + dx) << "," << (cy + dy)
                                  << ") has opaque pixel RGBA(" << int(c.GetR()) << "," << int(c.GetG())
                                  << "," << int(c.GetB()) << "," << int(c.GetAlpha()) << ")\n";
                        assert(false);
                    }
                }
            }
        }
    }
}

// 渲染一张指定预设与主题的设置中心实图，并校验深色主题下顶部预览区外角无刺眼白边溢出
void RenderPresetShowcase(const CLSID& pngClsid, mnsettings::Model model, int presetId,
                          const std::wstring& presetName, const std::wstring& tag, bool scrollBottom, int uiTheme) {
    model.preset = presetId;
    model.presetName = presetName;
    model.uiTheme = uiTheme;
    const int width = 980, height = 760;
    const float scale = 1.f;
    HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = width;
    bi.bmiHeader.biHeight = -height;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &pixels, nullptr, 0);
    assert(bitmap && pixels);
    auto old = SelectObject(dc, bitmap);

    mnsettings::View view;
    view.section = 0;
    if (scrollBottom) {
        mnsettings::Render(dc, width, height, scale, model, view);
        view.scroll = view.maxScroll;
    }
    mnsettings::Render(dc, width, height, scale, model, view);

    // 深色哑光主题顶部视图额外断言：当前预设预览框外角不能出现刺眼白角（RGB 同时 > 200）
    if (!scrollBottom && uiTheme == 1) {
        auto* img = mnsettings::Asset(presetId);
        assert(img);
        const float left = 184.f + 26.f;
        const float cw = width - 26.f - left;
        const float cardY = 54.f + 20.f + 30.f + 38.f;
        const float picX = left + 16.f;
        const float picY = cardY + 40.f;
        const float picW = cw - 32.f;
        const float picH = 54.f;
        const float ratio = (std::min)(picW / img->GetWidth(), picH / img->GetHeight());
        const float dw = img->GetWidth() * ratio;
        const float dh = img->GetHeight() * ratio;
        const float dx = picX;
        const float dy = picY + (picH - dh) / 2.f;
        const int samplePts[4][2] = {
            {int(dx) + 1, int(dy) + 1},
            {int(dx + dw) - 2, int(dy) + 1},
            {int(dx) + 1, int(dy + dh) - 2},
            {int(dx + dw) - 2, int(dy + dh) - 2}
        };
        const auto* bgra = static_cast<const BYTE*>(pixels);
        for (const auto& pt : samplePts) {
            if (pt[0] >= 0 && pt[0] < width && pt[1] >= 0 && pt[1] < height) {
                const size_t off = (static_cast<size_t>(pt[1]) * width + pt[0]) * 4;
                const int b = bgra[off], g = bgra[off + 1], r = bgra[off + 2];
                if (r > 200 && g > 200 && b > 200) {
                    std::cerr << "FAIL: rendered preview corner white bleed on preset-" << presetId
                              << " at (" << pt[0] << "," << pt[1] << ") RGB(" << r << "," << g << "," << b << ")\n";
                    assert(false);
                }
            }
        }
    }

    const std::wstring outName = L"artifacts/settings-native/screenshots/980-dpi100-" + tag +
                                 (uiTheme == 1 ? L"-dark" : L"-light") +
                                 (scrollBottom ? L"-bottom.png" : L"-top.png");
    Gdiplus::Bitmap output(bitmap, nullptr);
    assert(output.Save(outName.c_str(), &pngClsid, nullptr) == Gdiplus::Ok);
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

} // namespace

int wmain() {
    ULONG_PTR token;
    Gdiplus::GdiplusStartupInput startup;
    assert(Gdiplus::GdiplusStartup(&token, &startup, nullptr) == Gdiplus::Ok);

    CLSID png;
    UINT bytes = 0, count = 0;
    Gdiplus::GetImageEncodersSize(&count, &bytes);
    std::vector<BYTE> encoders(bytes);
    auto list = reinterpret_cast<Gdiplus::ImageCodecInfo*>(encoders.data());
    Gdiplus::GetImageEncoders(count, bytes, list);
    bool found = false;
    for (UINT i = 0; i < count; ++i) {
        if (wcscmp(list[i].MimeType, L"image/png") == 0) {
            png = list[i].Clsid;
            found = true;
        }
    }
    assert(found);
    std::filesystem::create_directories(L"artifacts/settings-native/screenshots");

    mnsettings::Model model;
    model.preset = 35;
    model.presetName = L"赫利孔极光液 · Helios Ether";
    model.version = L"" MNEMOSYNE_FILE_VERSION_STRING;
    model.repository = L"https://github.com/Sxd55/Nemesis-IME";
    model.automatic = true;
    model.canOneClickUpdate = true;
    model.hasRelease = true;
    model.updateVersion = L"v2026.12.19.1";
    model.updateSizeText = L"20.9 MB";
    model.updateNotes = L"• 新增苹果 iOS 26/27 实时桌面 WebGL2 物理液态玻璃皮肤\n• 升级微信/QQ 式一键下载与免点击无缝更新";
    model.updateText = L"发现新版本 v2026.12.19.1，点击「立即更新」即可一键升级。";
    model.diagnosticText = L"默认关闭，仅记录事件、耗时和错误码";
    int action = 1;
    auto& a = model.actions;
    a.minimize = action++; a.close = action++; a.save = action++; a.fontMenu = action++;
    a.punctuation = action++; a.manage = action++; a.importWords = action++; a.exportWords = action++;
    a.clear = action++; a.openData = action++; a.diagnostic = action++; a.install = action++;
    a.uninstall = action++; a.refresh = action++; a.openInstall = action++;

    // 1. 全部 16 套内嵌 PNG 的 Alpha 通道与四角透明硬门禁（且严禁包含已删除的 27 液态光学）
    assert(mnsettings::Asset(27) == nullptr);
    for (int id : mnsettings::kPresetIds) {
        assert(id != 27);
        VerifyEmbeddedThumbnail(id);
    }

    // 2. 全分辨率/全分页原生光栅回归（默认 A 极光玉白主题），并校验双主题切换按钮命中区存在
    int fixtures = 0;
    std::set<int> allPresets;
    bool sawLightBtn = false, sawDarkBtn = false;
    for (float scale : {1.f, 1.5f}) {
        for (int width : {980, 600}) {
            for (int section = 0; section < 4; ++section) {
                const int height = width == 980 ? 760 : 650;
                const int w = int(width * scale), h = int(height * scale);
                HDC dc = CreateCompatibleDC(nullptr);
                BITMAPINFO bi{};
                bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bi.bmiHeader.biWidth = w;
                bi.bmiHeader.biHeight = -h;
                bi.bmiHeader.biPlanes = 1;
                bi.bmiHeader.biBitCount = 32;
                bi.bmiHeader.biCompression = BI_RGB;
                void* pixels = nullptr;
                HBITMAP bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &pixels, nullptr, 0);
                assert(bitmap && pixels);
                auto old = SelectObject(dc, bitmap);
                mnsettings::View view;
                view.section = section;
                for (int bottom = 0; bottom < 2; ++bottom) {
                    if (bottom) view.scroll = view.maxScroll;
                    mnsettings::Render(dc, w, h, scale, model, view);
                    assert(view.maxScroll >= 0 && view.scroll <= view.maxScroll);
                    bool hasClose = false, hasNav = false;
                    for (const auto& hit : view.hits) {
                        assert(hit.rect.left >= 0 && hit.rect.top >= 0 && hit.rect.right <= w && hit.rect.bottom <= h);
                        assert(hit.action != a.save);
                        hasClose |= hit.action == a.close;
                        hasNav |= hit.action == mnsettings::NavMemory;
                        if (hit.action == mnsettings::UiThemeLight) sawLightBtn = true;
                        if (hit.action == mnsettings::UiThemeDark) sawDarkBtn = true;
                        if (hit.action >= mnsettings::PresetBase) allPresets.insert(hit.action - mnsettings::PresetBase);
                    }
                    assert(hasClose && hasNav);
                    auto name = L"artifacts/settings-native/screenshots/" + std::to_wstring(width) +
                                L"-dpi" + std::to_wstring(int(scale * 100)) + L"-section" +
                                std::to_wstring(section) + (bottom ? L"-bottom.png" : L"-top.png");
                    Gdiplus::Bitmap output(bitmap, nullptr);
                    assert(output.Save(name.c_str(), &png, nullptr) == Gdiplus::Ok);
                    ++fixtures;
                }
                mnsettings::CycleFocus(view, false);
                assert(view.focus != 0);
                mnsettings::ChangeSection(view, mnsettings::NavMemory);
                assert(view.scroll == 0 && view.section == 2 && view.focus == mnsettings::NavMemory);
                SelectObject(dc, old);
                DeleteObject(bitmap);
                DeleteDC(dc);
            }
        }
    }
    assert(allPresets.size() == 16 && allPresets.count(27) == 0);
    assert(sawLightBtn && sawDarkBtn);

    // 3. 重点双主题实拍回归截图：A 极光玉白（浅·默认）与 B 极光静曜（深·哑光）下的 32 水下焦散（顶+底）与 35 赫利孔极光液
    RenderPresetShowcase(png, model, 32, L"水下焦散 · Caustic Pool", L"preset32", false, 0);
    RenderPresetShowcase(png, model, 32, L"水下焦散 · Caustic Pool", L"preset32", true, 0);
    RenderPresetShowcase(png, model, 32, L"水下焦散 · Caustic Pool", L"preset32", false, 1);
    RenderPresetShowcase(png, model, 32, L"水下焦散 · Caustic Pool", L"preset32", true, 1);
    RenderPresetShowcase(png, model, 35, L"赫利孔极光液 · Helios Ether", L"preset35", false, 0);
    RenderPresetShowcase(png, model, 35, L"赫利孔极光液 · Helios Ether", L"preset35", false, 1);

    // 4. 焦点框专项截图验证：鼠标点击选中 34 半调印刷（无直角虚线框）vs 键盘 Tab 焦点（贴合圆角平滑外环）
    for (int kbd = 0; kbd < 2; ++kbd) {
        mnsettings::Model fm = model;
        fm.preset = 34;
        fm.presetName = L"半调印刷 · Halftone Screen";
        fm.uiTheme = 0;
        const int w = 980, h = 760;
        HDC dc = CreateCompatibleDC(nullptr);
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        void* px = nullptr;
        HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &px, nullptr, 0);
        auto old = SelectObject(dc, bmp);
        mnsettings::View fv;
        fv.section = 0;
        mnsettings::Render(dc, w, h, 1.f, fm, fv);
        fv.scroll = fv.maxScroll;
        fv.focus = mnsettings::PresetBase + 34;
        fv.keyboardFocus = (kbd == 1);
        mnsettings::Render(dc, w, h, 1.f, fm, fv);
        Gdiplus::Bitmap out(bmp, nullptr);
        const std::wstring name = kbd ? L"artifacts/settings-native/screenshots/980-focus-kbd-preset34.png"
                                      : L"artifacts/settings-native/screenshots/980-focus-mouse-preset34.png";
        assert(out.Save(name.c_str(), &png, nullptr) == Gdiplus::Ok);
        SelectObject(dc, old);
        DeleteObject(bmp);
        DeleteDC(dc);
    }

    mnsettings::ClearAssets();
    Gdiplus::GdiplusShutdown(token);
    std::cout << "PASS: " << fixtures
              << " native raster fixtures + 6 dual-theme showcases; all 16 thumbnails verified RGBA & zero white corners (preset 27 removed).\n";
    return 0;
}
