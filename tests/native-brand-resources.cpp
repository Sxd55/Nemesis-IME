// Inspect resource-only mappings. Never invokes installer, DLL entry point,
// registration, settings configuration or any real input/learning data.
#define NOMINMAX
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <gdiplus.h>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include "../brand-icons.h"

#pragma comment(lib,"user32.lib")
#pragma comment(lib,"gdi32.lib")
#pragma comment(lib,"gdiplus.lib")

namespace fs=std::filesystem;
#pragma pack(push,2)
struct IconHeader { WORD reserved,type,count; };
struct IconEntry { BYTE width,height,colors,reserved;WORD planes,bits;DWORD bytes,offset; };
struct GroupEntry { BYTE width,height,colors,reserved;WORD planes,bits;DWORD bytes;WORD id; };
#pragma pack(pop)
static_assert(sizeof(IconHeader)==6&&sizeof(IconEntry)==16&&sizeof(GroupEntry)==14);

struct Source { int id; const wchar_t* name;std::vector<BYTE> bytes; };
static constexpr int sizes[]={16,20,24,32,40,48,64,128,256};
static std::vector<BYTE> Read(const fs::path& path){
    std::ifstream input(path,std::ios::binary);assert(input);
    return std::vector<BYTE>((std::istreambuf_iterator<char>(input)),{});
}
struct Resource { const BYTE* bytes;DWORD size; };
static Resource Get(HMODULE module,int id,LPCWSTR type){
    HRSRC resource=FindResourceW(module,MAKEINTRESOURCEW(id),type);assert(resource);
    HGLOBAL loaded=LoadResource(module,resource);assert(loaded);
    auto* data=static_cast<const BYTE*>(LockResource(loaded));assert(data);
    return {data,SizeofResource(module,resource)};
}
static const IconEntry& Entry(const Source& source,size_t index){
    return *reinterpret_cast<const IconEntry*>(source.bytes.data()+sizeof(IconHeader)+index*sizeof(IconEntry));
}
static void SourceStructure(const Source& source){
    assert(source.bytes.size()>sizeof(IconHeader));
    auto& header=*reinterpret_cast<const IconHeader*>(source.bytes.data());
    assert(header.reserved==0&&header.type==1&&header.count==std::size(sizes));
    assert(source.bytes.size()>=sizeof(IconHeader)+header.count*sizeof(IconEntry));
    for(size_t i=0;i<header.count;++i){
        const auto& entry=Entry(source,i);const int width=entry.width?entry.width:256,height=entry.height?entry.height:256;
        assert(width==sizes[i]&&height==sizes[i]&&entry.bytes>0);
        assert(entry.offset<=source.bytes.size()&&entry.bytes<=source.bytes.size()-entry.offset);
    }
}
static void NativeAlpha(HICON icon,int size,int group,bool exactPalette=true){
    ICONINFO info{};assert(GetIconInfo(icon,&info));assert(info.hbmColor&&info.hbmMask);
    BITMAP bitmap{};assert(GetObjectW(info.hbmColor,sizeof(bitmap),&bitmap));
    assert(bitmap.bmWidth==size&&bitmap.bmHeight==size&&bitmap.bmBitsPixel==32);
    HDC dc=CreateCompatibleDC(nullptr);BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth=size;bi.bmiHeader.biHeight=-size;bi.bmiHeader.biPlanes=1;
    bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
    std::vector<DWORD> pixels(size*size);assert(GetDIBits(dc,info.hbmColor,0,size,pixels.data(),&bi,DIB_RGB_COLORS)==size);
    size_t transparent=0,visible=0,partial=0,approvedInk=0,approvedTile=0;
    const DWORD ink=group==101?0x00D4C3E1:group==102?0x00604C76:0x00CDBBDC;
    for(DWORD pixel:pixels){const auto alpha=pixel>>24;transparent+=alpha==0;visible+=alpha!=0;partial+=alpha>0&&alpha<255;
        approvedInk+=alpha==255&&(pixel&0xffffff)==ink;
        approvedTile+=alpha==255&&(pixel&0xffffff)==0x0034283F;}
    assert(transparent>0&&visible>0&&partial>0);
    // Colors are exact in the original resource frames. Arbitrary sizes such
    // as 80px may be interpolated by GDI and need not retain exact RGB values.
    if(exactPalette&&size>=64){assert(approvedInk>0);if(group==101)assert(approvedTile>0);}
    // Both transparent glyphs and the rounded application tile must preserve
    // transparent corners, including the smallest Windows-loaded icon.
    assert((pixels.front()>>24)==0&&(pixels[size-1]>>24)==0);
    DeleteDC(dc);DeleteObject(info.hbmColor);DeleteObject(info.hbmMask);
}
static void GroupMatches(HMODULE module,const Source& source){
    auto group=Get(module,source.id,RT_GROUP_ICON);
    assert(group.size>=sizeof(IconHeader));const auto& header=*reinterpret_cast<const IconHeader*>(group.bytes);
    assert(header.reserved==0&&header.type==1&&header.count==std::size(sizes));
    assert(group.size==sizeof(IconHeader)+header.count*sizeof(GroupEntry));
    for(size_t i=0;i<header.count;++i){
        const auto& actual=*reinterpret_cast<const GroupEntry*>(group.bytes+sizeof(IconHeader)+i*sizeof(GroupEntry));
        const auto& expected=Entry(source,i);
        assert(actual.width==expected.width&&actual.height==expected.height&&actual.bytes==expected.bytes);
        auto image=Get(module,actual.id,RT_ICON);assert(image.size==expected.bytes);
        assert(memcmp(image.bytes,source.bytes.data()+expected.offset,image.size)==0);
        HICON icon=static_cast<HICON>(LoadImageW(module,MAKEINTRESOURCEW(source.id),IMAGE_ICON,sizes[i],sizes[i],0));
        assert(icon);NativeAlpha(icon,sizes[i],source.id);DestroyIcon(icon);
    }
}
static CLSID PngEncoder(){
    UINT count=0,bytes=0;assert(Gdiplus::GetImageEncodersSize(&count,&bytes)==Gdiplus::Ok);
    std::vector<BYTE> memory(bytes);auto* codecs=reinterpret_cast<Gdiplus::ImageCodecInfo*>(memory.data());
    assert(Gdiplus::GetImageEncoders(count,bytes,codecs)==Gdiplus::Ok);
    for(UINT i=0;i<count;++i)if(wcscmp(codecs[i].MimeType,L"image/png")==0)return codecs[i].Clsid;
    assert(false);return {};
}
static void DrawProof(HMODULE module,const fs::path& output){
    constexpr int width=990,height=380;HDC dc=CreateCompatibleDC(nullptr);BITMAPINFO bi{};
    bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=width;bi.bmiHeader.biHeight=-height;
    bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
    void* pixels=nullptr;HBITMAP bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&pixels,nullptr,0);assert(bitmap&&pixels);
    auto old=SelectObject(dc,bitmap);
    for(int row=0;row<3;++row){
        RECT rect{0,row*120,width,(row+1)*120};HBRUSH brush=CreateSolidBrush(row==2?RGB(40,33,48):RGB(248,250,247));
        FillRect(dc,&rect,brush);DeleteObject(brush);
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,row==2?RGB(230,225,235):RGB(36,49,40));
        const wchar_t* label=row==0?L"101 · application":row==1?L"102 · light shell":L"103 · dark shell";
        TextOutW(dc,12,row*120+8,label,(int)wcslen(label));
        for(size_t i=0;i<std::size(sizes);++i){
            // Draw 16–64 at their true native size; big resources have a
            // separate single-size export below to avoid misleading shrink.
            if(sizes[i]>64)continue;
            const int x=18+(int)i*118,y=row*120+48;
            HICON icon=static_cast<HICON>(LoadImageW(module,MAKEINTRESOURCEW(101+row),IMAGE_ICON,sizes[i],sizes[i],0));assert(icon);
            assert(DrawIconEx(dc,x,y,icon,sizes[i],sizes[i],0,nullptr,DI_NORMAL));DestroyIcon(icon);
            const auto labelSize=std::to_wstring(sizes[i])+L" px";TextOutW(dc,x,row*120+28,labelSize.c_str(),(int)labelSize.size());
        }
    }
    const auto png=PngEncoder();Gdiplus::Bitmap image(bitmap,nullptr);assert(image.Save(output.c_str(),&png,nullptr)==Gdiplus::Ok);
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
}
static void WindowIcons(HMODULE module){
    // Exercise the production settings helper on our own hidden fixture only.
    // The production settings entry point and configuration loader are not run.
    WNDCLASSEXW type{};type.cbSize=sizeof(type);type.hInstance=GetModuleHandleW(nullptr);
    type.lpfnWndProc=DefWindowProcW;type.lpszClassName=L"Mnemosyne.BrandResourceFixture";
    type.hIcon=static_cast<HICON>(LoadImageW(module,MAKEINTRESOURCEW(101),IMAGE_ICON,32,32,0));
    type.hIconSm=static_cast<HICON>(LoadImageW(module,MAKEINTRESOURCEW(101),IMAGE_ICON,16,16,0));
    assert(type.hIcon&&type.hIconSm&&RegisterClassExW(&type));
    HWND window=CreateWindowExW(WS_EX_TOOLWINDOW,type.lpszClassName,L"Synthetic brand resource fixture",WS_POPUP,0,0,32,32,nullptr,nullptr,type.hInstance,nullptr);
    assert(window&&!IsWindowVisible(window));
    assert(reinterpret_cast<HICON>(GetClassLongPtrW(window,GCLP_HICON))==type.hIcon);
    assert(reinterpret_cast<HICON>(GetClassLongPtrW(window,GCLP_HICONSM))==type.hIconSm);
    const DWORD baselineGdi=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    const DWORD baselineUser=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);
    for(int round=0;round<20;++round){for(UINT dpi:{96u,120u,144u,192u,240u,288u,384u}){
        assert(mnbrand::ApplyWindowIcons(window,module,dpi));
        auto largeIcon=reinterpret_cast<HICON>(SendMessageW(window,WM_GETICON,ICON_BIG,0));
        auto smallIcon=reinterpret_cast<HICON>(SendMessageW(window,WM_GETICON,ICON_SMALL,0));
        assert(largeIcon&&smallIcon&&largeIcon==GetPropW(window,mnbrand::kLargeProperty)&&smallIcon==GetPropW(window,mnbrand::kSmallProperty));
        NativeAlpha(largeIcon,MulDiv(32,dpi,96),101,false);NativeAlpha(smallIcon,MulDiv(16,dpi,96),101,false);
    }
        mnbrand::ReleaseWindowIcons(window);
        assert(!GetPropW(window,mnbrand::kLargeProperty)&&!GetPropW(window,mnbrand::kSmallProperty));
        assert(!SendMessageW(window,WM_GETICON,ICON_BIG,0)&&!SendMessageW(window,WM_GETICON,ICON_SMALL,0));
        assert(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)==baselineGdi);
        assert(GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS)==baselineUser);
    }
    assert(DestroyWindow(window)&&UnregisterClassW(type.lpszClassName,type.hInstance));
    DestroyIcon(type.hIcon);DestroyIcon(type.hIconSm);
}
int wmain(int argc,wchar_t** argv){
    const fs::path release=fs::absolute(argc>1?fs::path(argv[1]):fs::path(L"artifacts/release"));
    const fs::path brand=fs::absolute(argc>2?fs::path(argv[2]):fs::path(L"assets/brand"));
    std::vector<Source> sources={{101,L"mnemosyne.ico",{}},{102,L"mnemosyne-light.ico",{}},{103,L"mnemosyne-dark.ico",{}}};
    for(auto& source:sources){source.bytes=Read(brand/source.name);SourceStructure(source);}
    Gdiplus::GdiplusStartupInput startup;ULONG_PTR token=0;assert(Gdiplus::GdiplusStartup(&token,&startup,nullptr)==Gdiplus::Ok);
    fs::path report=fs::absolute(L"artifacts/brand-resources");fs::create_directories(report);
    size_t modules=0,images=0;
    for(const wchar_t* name:{L"tip_x64.dll",L"MMfreeSetup.exe",L"MMfreeWebUI.exe",L"installer-stub.exe",L"MMfreeIME-Setup.exe"}){
        const auto path=release/name;
        HMODULE module=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_AS_DATAFILE|LOAD_LIBRARY_AS_IMAGE_RESOURCE);assert(module);
        for(const auto& source:sources){GroupMatches(module,source);images+=std::size(sizes);}
        WindowIcons(module);
        DrawProof(module,report/(fs::path(name).stem().wstring()+L"-icons.png"));
        assert(FreeLibrary(module));++modules;
    }
    Gdiplus::GdiplusShutdown(token);
    std::ofstream result(report/L"validation.json");
    result<<"{\"modules\":"<<modules<<",\"resource_groups_per_module\":3,\"exact_source_image_matches\":"<<images
          <<",\"resource_alpha_checks\":"<<images<<",\"native_alpha_checks\":"<<images+modules*7*20*2<<",\"hidden_fixture_dpi_transitions\":"<<modules*7*20
          <<",\"gdi_user_object_growth\":false"
          <<",\"target_entrypoints_executed\":false,\"installer_executed\":false,\"system_registration_changed\":false,\"real_user_data_accessed\":false}\n";
    std::cout<<"PASS "<<modules<<" resource-only module mappings, "<<images<<" exact ICO-image matches and native multi-DPI alpha checks, "<<modules*7*20<<" production-helper DPI transitions on hidden fixtures; no GDI/USER growth. No target entry point executed.\n";
}
