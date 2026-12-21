// In-memory native view fixtures only. Does not load the real settings app or data.
#define UNICODE
#define _UNICODE
#define NOMINMAX
#include "../approved-settings-native.h"
#include "../build-version.h"
#include <cassert>
#include <filesystem>
#include <iostream>
#include <set>

int wmain(){
    ULONG_PTR token;Gdiplus::GdiplusStartupInput startup;
    assert(Gdiplus::GdiplusStartup(&token,&startup,nullptr)==Gdiplus::Ok);
    CLSID png;UINT bytes=0,count=0;Gdiplus::GetImageEncodersSize(&count,&bytes);
    std::vector<BYTE> encoders(bytes);auto list=(Gdiplus::ImageCodecInfo*)encoders.data();
    Gdiplus::GetImageEncoders(count,bytes,list);bool found=false;
    for(UINT i=0;i<count;++i)if(wcscmp(list[i].MimeType,L"image/png")==0){png=list[i].Clsid;found=true;}
    assert(found);std::filesystem::create_directories(L"artifacts/settings-native/screenshots");
    mnsettings::Model model;model.preset=35;model.presetName=L"赫利孔极光液 · Helios Ether";
    model.version=L"" MNEMOSYNE_FILE_VERSION_STRING;model.repository=L"https://github.com/Sxd55/Nemesis-IME";model.automatic=true;
    model.canOneClickUpdate=true;model.hasRelease=true;model.updateVersion=L"v2026.12.19.1";model.updateSizeText=L"20.9 MB";
    model.updateNotes=L"• 新增苹果 iOS 26/27 实时桌面 WebGL2 物理液态玻璃皮肤\n• 升级微信/QQ 式一键下载与免点击无缝更新";
    model.updateText=L"发现新版本 v2026.12.19.1，点击「立即更新」即可一键升级。";
    model.diagnosticText=L"默认关闭，仅记录事件、耗时和错误码";
    int action=1;auto& a=model.actions;a.minimize=action++;a.close=action++;a.save=action++;a.fontMenu=action++;
    a.punctuation=action++;a.manage=action++;a.importWords=action++;a.exportWords=action++;a.clear=action++;
    a.openData=action++;a.diagnostic=action++;a.install=action++;a.uninstall=action++;a.refresh=action++;a.openInstall=action++;
    for(int id:mnsettings::kPresetIds){auto image=mnsettings::Asset(id);assert(image&&image->GetWidth()>100&&image->GetHeight()>20);}
    int fixtures=0;std::set<int> allPresets;
    for(float scale:{1.f,1.5f})for(int width:{980,600})for(int section=0;section<4;++section){
        const int height=width==980?760:650,w=int(width*scale),h=int(height*scale);
        HDC dc=CreateCompatibleDC(nullptr);BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth=w;bi.bmiHeader.biHeight=-h;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
        bi.bmiHeader.biCompression=BI_RGB;void* pixels=nullptr;HBITMAP bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&pixels,nullptr,0);
        assert(bitmap&&pixels);auto old=SelectObject(dc,bitmap);mnsettings::View view;view.section=section;
        for(int bottom=0;bottom<2;++bottom){
            if(bottom)view.scroll=view.maxScroll;
            mnsettings::Render(dc,w,h,scale,model,view);
            assert(view.maxScroll>=0&&view.scroll<=view.maxScroll);bool hasClose=false,hasNav=false;
            for(const auto& hit:view.hits){assert(hit.rect.left>=0&&hit.rect.top>=0&&hit.rect.right<=w&&hit.rect.bottom<=h);
                assert(hit.action!=a.save);hasClose|=hit.action==a.close;hasNav|=hit.action==mnsettings::NavMemory;
                if(hit.action>=mnsettings::PresetBase)allPresets.insert(hit.action-mnsettings::PresetBase);
            }assert(hasClose&&hasNav);
            auto name=L"artifacts/settings-native/screenshots/"+std::to_wstring(width)+L"-dpi"+std::to_wstring(int(scale*100))+L"-section"+std::to_wstring(section)+(bottom?L"-bottom.png":L"-top.png");
            Gdiplus::Bitmap output(bitmap,nullptr);assert(output.Save(name.c_str(),&png,nullptr)==Gdiplus::Ok);++fixtures;
        }
        mnsettings::CycleFocus(view,false);assert(view.focus!=0);mnsettings::ChangeSection(view,mnsettings::NavMemory);assert(view.scroll==0&&view.section==2&&view.focus==mnsettings::NavMemory);
        SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
    }
    assert(allPresets.size()==17);mnsettings::ClearAssets();Gdiplus::GdiplusShutdown(token);
    std::cout<<"PASS: "<<fixtures<<" native raster fixtures; 17 real embedded thumbnails; 100/150% DPI, narrow scrolling, clipped hit regions, instant-apply footer and focus.\n";
}
