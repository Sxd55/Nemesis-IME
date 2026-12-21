// Approved Mnemosyne settings, Helios Obsidian edition (2026-12-21): native Win32/GDI+ view.
// Matches Twin Springs (C·旋流双滴 × 赫利孔极光) & default skin D02 (赫利孔极光液 / ds-ether).
// Instant-apply UX: clicking presets, font size, or toggles saves immediately (no "保存并应用" button).
#pragma once
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "approved-settings-thumbnails.h"
#include "approved-brand-png.h"

namespace mnsettings {
enum Action { NavAppearance=8000,NavTyping,NavMemory,NavUpdates,
    FontMinus=8050,FontPlus,FontReset,RepoSave,AutoUpdates,CheckUpdates,OpenRelease,RepoEdit,
    InstallUpdate,CancelUpdate,SkipUpdate,
    PresetBase=8100 };
struct Actions { int minimize=0,close=0,save=0,fontMenu=0,punctuation=0,manage=0,
    importWords=0,exportWords=0,clear=0,openData=0,diagnostic=0,install=0,uninstall=0,refresh=0,openInstall=0; };
struct Model {
    int preset=35,font=14; bool punctuation=true,installed=false,diagnosticActive=false,automatic=false,updateBusy=false,hasRelease=false;
    bool canOneClickUpdate=false,updateDownloading=false;
    int updatePercent=0;
    std::wstring presetName,diagnosticText,repository,updateText,version=L"",notice;
    std::wstring updateVersion,updateSizeText,updateNotes,updateProgressText;
    Actions actions;
};
struct Hit { RECT rect{}; int action=0; };
struct View {
    int section=0,scroll=0,maxScroll=0,viewportHeight=0,hover=0,pressed=0,focus=0;
    RECT thumb{},viewport{},repositoryRect{}; std::vector<Hit> hits;
};
inline constexpr int kPresetIds[]={35,8,10,11,17,18,19,25,26,27,28,29,30,31,32,33,34};
inline constexpr const wchar_t* kPresetTitles[]={L"赫利孔极光液",L"字符故障",L"分形脉冲",L"液态玻璃",L"酸性切片",L"波普艺术",L"合成波",L"Dot Field",L"Micro Slats",L"液态光学",L"电子墨水屏",L"瑞士网格",L"磁针场",L"有序抖动场",L"水下焦散",L"测绘等高线",L"半调印刷"};

// Helios Obsidian 色板（深曜极光：呼应 D02 赫利孔极光液）
inline constexpr COLORREF kSurface    = RGB(12, 11, 24);    // #0C0B18 主背景
inline constexpr COLORREF kSidebar    = RGB(16, 14, 32);    // #100E20 侧边栏
inline constexpr COLORREF kCard       = RGB(21, 19, 41);    // #151329 卡片底
inline constexpr COLORREF kCardActive = RGB(27, 24, 52);    // #1B1834 选中卡片底
inline constexpr COLORREF kSoft       = RGB(30, 27, 54);    // #1E1B36 次级按钮
inline constexpr COLORREF kSoftHover  = RGB(39, 36, 71);    // #272447 次级悬停
inline constexpr COLORREF kSoftDown   = RGB(48, 43, 86);    // #302B56 次级按下
inline constexpr COLORREF kInputBg    = RGB(14, 13, 29);    // #0E0D1D 输入框底
inline constexpr COLORREF kTrack      = RGB(34, 32, 63);    // #22203F 轨道底
inline constexpr COLORREF kBorder     = RGB(54, 48, 88);    // #363058 淡紫边框
inline constexpr COLORREF kRule       = RGB(40, 36, 68);    // #282444 分割线
inline constexpr COLORREF kInk        = RGB(243, 242, 251); // #F3F2FB 主文本
inline constexpr COLORREF kMuted      = RGB(158, 155, 192); // #9E9BC0 次文本
inline constexpr COLORREF kAccent     = RGB(139, 92, 246);  // #8B5CF6 紫罗兰主色
inline constexpr COLORREF kIndigo     = RGB(99, 102, 241);  // #6366F1 靛蓝
inline constexpr COLORREF kSky        = RGB(56, 189, 248);  // #38BDF8 晴空
inline constexpr COLORREF kSkyText    = RGB(125, 211, 252); // #7DD3FC 浅天青字
inline constexpr COLORREF kVioletText = RGB(196, 181, 253); // #C4B5FD 淡紫字
inline constexpr COLORREF kDanger     = RGB(217, 70, 70);   // 危险红

inline Gdiplus::Color C(COLORREF c,BYTE alpha=255){return Gdiplus::Color(alpha,GetRValue(c),GetGValue(c),GetBValue(c));}

inline void BuildRoundPath(Gdiplus::GraphicsPath& path,float x,float y,float w,float h,float radius){
    const float r=(std::min)(radius,(std::min)(w,h)/2),d=r*2;
    if(d<=0.5f){path.AddRectangle(Gdiplus::RectF(x,y,w,h));return;}
    path.AddArc(x,y,d,d,180,90);path.AddArc(x+w-d,y,d,d,270,90);
    path.AddArc(x+w-d,y+h-d,d,d,0,90);path.AddArc(x,y+h-d,d,d,90,90);path.CloseFigure();
}
inline void Round(Gdiplus::Graphics& g,float x,float y,float w,float h,float radius,COLORREF color,BYTE alpha=255){
    if(w<=0||h<=0)return;Gdiplus::GraphicsPath path;BuildRoundPath(path,x,y,w,h,radius);
    Gdiplus::SolidBrush brush(C(color,alpha));g.FillPath(&brush,&path);
}
inline void StrokeRound(Gdiplus::Graphics& g,float x,float y,float w,float h,float radius,COLORREF color,float width=1.f,BYTE alpha=255){
    if(w<=0||h<=0)return;Gdiplus::GraphicsPath path;BuildRoundPath(path,x,y,w,h,radius);
    Gdiplus::Pen pen(C(color,alpha),width);g.DrawPath(&pen,&path);
}
inline void RoundHelios(Gdiplus::Graphics& g,float x,float y,float w,float h,float radius,float bright=1.0f){
    if(w<=0||h<=0)return;Gdiplus::GraphicsPath path;BuildRoundPath(path,x,y,w,h,radius);
    auto clampB=[&](int v){return (BYTE)(std::max)(0,(std::min)(255,int(v*bright)));};
    Gdiplus::LinearGradientBrush br(Gdiplus::PointF(x,y),Gdiplus::PointF(x+w,y+h),
        Gdiplus::Color(255,clampB(99),clampB(102),clampB(241)),
        Gdiplus::Color(255,clampB(56),clampB(189),clampB(248)));
    Gdiplus::Color cols[3]={
        Gdiplus::Color(255,clampB(99),clampB(102),clampB(241)),
        Gdiplus::Color(255,clampB(139),clampB(92),clampB(246)),
        Gdiplus::Color(255,clampB(56),clampB(189),clampB(248))
    };
    Gdiplus::REAL pos[3]={0.f,0.56f,1.f};
    br.SetInterpolationColors(cols,pos,3);
    g.FillPath(&br,&path);
    Gdiplus::Pen hi(Gdiplus::Color(70,255,255,255),1.f);
    g.DrawLine(&hi,x+radius,y+0.8f,x+w-radius,y+0.8f);
}
inline void StrokeRoundHelios(Gdiplus::Graphics& g,float x,float y,float w,float h,float radius,float width=1.4f,BYTE alpha=230){
    if(w<=0||h<=0)return;Gdiplus::GraphicsPath path;BuildRoundPath(path,x,y,w,h,radius);
    Gdiplus::LinearGradientBrush br(Gdiplus::PointF(x,y),Gdiplus::PointF(x+w,y+h),
        Gdiplus::Color(alpha,99,102,241),Gdiplus::Color(alpha,56,189,248));
    Gdiplus::Color cols[3]={Gdiplus::Color(alpha,99,102,241),Gdiplus::Color(alpha,139,92,246),Gdiplus::Color(alpha,56,189,248)};
    Gdiplus::REAL pos[3]={0.f,0.52f,1.f};
    br.SetInterpolationColors(cols,pos,3);
    Gdiplus::Pen pen(&br,width);g.DrawPath(&pen,&path);
}
inline void DrawGlowCircle(Gdiplus::Graphics& g,float cx,float cy,float r,BYTE cr,BYTE cg,BYTE cb,BYTE alpha){
    Gdiplus::GraphicsPath path;path.AddEllipse(cx-r,cy-r,r*2.f,r*2.f);
    Gdiplus::PathGradientBrush pgb(&path);
    pgb.SetCenterColor(Gdiplus::Color(alpha,cr,cg,cb));
    Gdiplus::Color sur[1]={Gdiplus::Color(0,cr,cg,cb)};
    INT count=1;pgb.SetSurroundColors(sur,&count);
    g.FillPath(&pgb,&path);
}
inline void DrawBackdrop(Gdiplus::Graphics& g,float w,float h){
    g.Clear(C(kSurface));
    DrawGlowCircle(g,w*0.08f,h*0.06f,(std::max)(240.f,w*0.38f),99,102,241,42);
    DrawGlowCircle(g,w*0.92f,h*0.94f,(std::max)(220.f,w*0.36f),56,189,248,28);
    DrawGlowCircle(g,w*0.85f,h*0.06f,(std::max)(180.f,w*0.28f),139,92,246,26);
}
inline void DrawAuroraEdge(Gdiplus::Graphics& g,float w,float height=2.f){
    Gdiplus::LinearGradientBrush br(Gdiplus::PointF(0,0),Gdiplus::PointF(w,0),
        Gdiplus::Color(40,99,102,241),Gdiplus::Color(40,56,189,248));
    Gdiplus::Color cols[5]={
        Gdiplus::Color(40,99,102,241),
        Gdiplus::Color(255,99,102,241),
        Gdiplus::Color(255,139,92,246),
        Gdiplus::Color(255,56,189,248),
        Gdiplus::Color(40,56,189,248)
    };
    Gdiplus::REAL pos[5]={0.f,0.22f,0.52f,0.80f,1.f};
    br.SetInterpolationColors(cols,pos,5);
    g.FillRectangle(&br,0.f,0.f,w,height);
}
inline void Text(Gdiplus::Graphics& g,const std::wstring& text,float x,float y,float w,float h,float size=13,
                 COLORREF color=kInk,bool bold=false,bool center=false){
    Gdiplus::Font font(L"Microsoft YaHei UI",size,bold?Gdiplus::FontStyleBold:Gdiplus::FontStyleRegular,Gdiplus::UnitPixel);
    Gdiplus::SolidBrush brush(C(color));Gdiplus::StringFormat format;
    format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    if(center)format.SetAlignment(Gdiplus::StringAlignmentCenter);
    g.DrawString(text.c_str(),(INT)text.size(),&font,Gdiplus::RectF(x,y,w,h),&format,&brush);
}
inline void Rule(Gdiplus::Graphics& g,float x,float y,float w){Gdiplus::Pen p(C(kRule),1);g.DrawLine(&p,x,y,x+w,y);}
struct Image { IStream* stream=nullptr;Gdiplus::Bitmap* bitmap=nullptr;
    ~Image(){delete bitmap;if(stream)stream->Release();} };
inline std::vector<std::unique_ptr<Image>>& Images(){static std::vector<std::unique_ptr<Image>> values;return values;}
inline Gdiplus::Bitmap* Asset(int id){
    auto& images=Images();if(images.empty())for(const auto& png:kPngAssets){
        auto value=std::make_unique<Image>();HGLOBAL bytes=GlobalAlloc(GMEM_MOVEABLE,png.size);
        if(bytes){void* memory=GlobalLock(bytes);if(memory){memcpy(memory,png.data,png.size);GlobalUnlock(bytes);
            if(SUCCEEDED(CreateStreamOnHGlobal(bytes,TRUE,&value->stream)))value->bitmap=Gdiplus::Bitmap::FromStream(value->stream);
            else GlobalFree(bytes);}else GlobalFree(bytes);}
        images.push_back(std::move(value));
    }
    for(size_t i=0;i<sizeof(kPngAssets)/sizeof(kPngAssets[0]);++i)if(kPngAssets[i].id==id)return images[i]->bitmap;
    return nullptr;
}
inline std::unique_ptr<Image>& BrandImage(){static std::unique_ptr<Image> image;return image;}
inline void BrandMark(Gdiplus::Graphics& g,float x,float y,float size){
    auto& image=BrandImage();
    if(!image){image=std::make_unique<Image>();HGLOBAL bytes=GlobalAlloc(GMEM_MOVEABLE,sizeof(mnbrand::kHeaderPng));
        if(bytes){void* memory=GlobalLock(bytes);if(memory){memcpy(memory,mnbrand::kHeaderPng,sizeof(mnbrand::kHeaderPng));GlobalUnlock(bytes);
            if(SUCCEEDED(CreateStreamOnHGlobal(bytes,TRUE,&image->stream)))image->bitmap=Gdiplus::Bitmap::FromStream(image->stream);
            else GlobalFree(bytes);}else GlobalFree(bytes);}}
    if(image->bitmap&&image->bitmap->GetLastStatus()==Gdiplus::Ok){
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.DrawImage(image->bitmap,Gdiplus::RectF(x,y,size,size));
    }
}
inline void ClearAssets(){Images().clear();BrandImage().reset();}
inline void Picture(Gdiplus::Graphics& g,int id,float x,float y,float w,float h){
    auto* image=Asset(id);if(!image||image->GetLastStatus()!=Gdiplus::Ok)return;
    float ratio=(std::min)(w/image->GetWidth(),h/image->GetHeight());
    float dw=image->GetWidth()*ratio,dh=image->GetHeight()*ratio;
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    g.DrawImage(image,Gdiplus::RectF(x,y+(h-dh)/2,dw,dh));
}
inline void Icon(Gdiplus::Graphics& g,int kind,float x,float y,COLORREF color){
    Gdiplus::Pen pen(C(color),1.4f);pen.SetStartCap(Gdiplus::LineCapRound);pen.SetEndCap(Gdiplus::LineCapRound);
    if(kind==0){g.DrawRectangle(&pen,x+2,y+2,16.f,16.f);g.DrawLine(&pen,x+2,y+11,x+18,y+11);g.DrawLine(&pen,x+11,y+2,x+11,y+11);}
    else if(kind==1){g.DrawLine(&pen,x+5,y+2,x+2,y+2);g.DrawLine(&pen,x+2,y+2,x+2,y+18);g.DrawLine(&pen,x+2,y+18,x+5,y+18);
        g.DrawLine(&pen,x+15,y+2,x+18,y+2);g.DrawLine(&pen,x+18,y+2,x+18,y+18);g.DrawLine(&pen,x+18,y+18,x+15,y+18);g.DrawLine(&pen,x+9,y+6,x+7,y+10);g.DrawLine(&pen,x+7,y+10,x+9,y+14);g.DrawLine(&pen,x+12,y+6,x+14,y+10);g.DrawLine(&pen,x+14,y+10,x+12,y+14);}
    else if(kind==2){g.DrawRectangle(&pen,x+2,y+2,16.f,16.f);g.DrawLine(&pen,x+6,y+2,x+6,y+18);g.DrawLine(&pen,x+10,y+7,x+15,y+7);g.DrawLine(&pen,x+10,y+12,x+15,y+12);}
    else {g.DrawArc(&pen,x+3,y+3,14.f,14.f,205.f,260.f);g.DrawLine(&pen,x+2,y+3,x+2,y+8);g.DrawLine(&pen,x+2,y+8,x+7,y+8);}
}
inline int HitTest(const View& v,POINT point){for(const auto& hit:v.hits)if(PtInRect(&hit.rect,point))return hit.action;return 0;}
inline bool ChangeSection(View& v,int action){if(action<NavAppearance||action>NavUpdates)return false;v.section=action-NavAppearance;v.scroll=0;v.focus=action;return true;}
inline int CycleFocus(View& v,bool reverse){if(v.hits.empty())return 0;int at=-1;
    for(size_t i=0;i<v.hits.size();++i)if(v.hits[i].action==v.focus){at=(int)i;break;}
    if(at<0)at=reverse?0:-1;
    at=(at+(reverse?-1:1)+(int)v.hits.size())%(int)v.hits.size();v.focus=v.hits[at].action;return v.focus;}

inline void Render(HDC destination,int pixelWidth,int pixelHeight,float scale,const Model& m,View& v){
    if(pixelWidth<=0||pixelHeight<=0)return;
    HDC dc=CreateCompatibleDC(destination);HBITMAP bitmap=CreateCompatibleBitmap(destination,pixelWidth,pixelHeight);auto old=SelectObject(dc,bitmap);
    {
    Gdiplus::Graphics g(dc);g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);g.ScaleTransform(scale,scale);
    const float w=pixelWidth/scale,h=pixelHeight/scale,head=55,footer=56;
    DrawBackdrop(g,w,h);
    const bool compact=w<640;const float side=compact?0:(w<780?154:182),bodyTop=head+(compact?58:0),bodyBottom=h-footer;
    const float left=side+(compact?20.f:28.f),right=w-28,cw=right-left,visible=(std::max)(80.f,bodyBottom-bodyTop);
    v.hits.clear();v.repositoryRect={};v.viewport={int(side*scale),int(bodyTop*scale),pixelWidth,int(bodyBottom*scale)};v.viewportHeight=int(visible*scale);
    auto hit=[&](float x,float y,float width,float height,int action,bool clip=true){
        if(!action)return;RECT r{int(x*scale),int(y*scale),int((x+width)*scale),int((y+height)*scale)};
        if(clip){RECT intersect{};if(!IntersectRect(&intersect,&r,&v.viewport))return;r=intersect;}
        v.hits.push_back({r,action});
    };
    auto focus=[&](float x,float y,float width,float height,int action){if(action&&v.focus==action){Gdiplus::Pen p(C(kSky),1.5f);p.SetDashStyle(Gdiplus::DashStyleDot);g.DrawRectangle(&p,x+2,y+2,width-4,height-4);}};
    auto button=[&](const std::wstring& label,float x,float y,float width,int action,bool primary=false,bool enabled=true,float height=34){
        const bool over=action==v.hover,down=action==v.pressed;
        if(primary&&enabled){
            RoundHelios(g,x,y,width,height,8.f,down?0.86f:(over?1.10f:1.0f));
        }else{
            COLORREF bg=enabled?(down?kSoftDown:(over?kSoftHover:kSoft)):RGB(23,21,40);
            Round(g,x,y,width,height,8.f,bg);
            StrokeRound(g,x+0.5f,y+0.5f,width-1.f,height-1.f,8.f,enabled&&over?kAccent:kBorder,1.f);
        }
        Text(g,label,x+8,y,width-16,height,12,enabled?(primary?RGB(255,255,255):kInk):kMuted,primary,true);
        if(enabled){hit(x,y,width,height,action);focus(x,y,width,height,action);}
    };
    auto toggleSwitch=[&](float tx,float ty,bool on,int action){
        if(on)RoundHelios(g,tx,ty,38.f,22.f,11.f,1.f);
        else Round(g,tx,ty,38.f,22.f,11.f,kTrack);
        Round(g,tx+(on?19.f:3.f),ty+3.f,16.f,16.f,8.f,RGB(255,255,255));
        hit(tx-8.f,ty-10.f,54.f,42.f,action);focus(tx-8.f,ty-10.f,54.f,42.f,action);
    };

    // 顶栏（双泉徽标 + Mnemosyne 设置）
    BrandMark(g,22,16,23);
    Text(g,L"Mnemosyne",55,0,126,head,18,kInk,true);Text(g,L"设置",182,0,80,head,12,kMuted);
    button(L"−",w-96,10,34,m.actions.minimize,false,true,32);hit(w-96,10,34,32,m.actions.minimize,false);
    button(L"×",w-54,10,34,m.actions.close,false,true,32);hit(w-54,10,34,32,m.actions.close,false);
    Rule(g,0,head,w);

    const wchar_t* sections[]={L"外观与预设",L"输入与标点",L"个人记忆",L"关于与更新"};
    if(!compact){
        Gdiplus::SolidBrush nav(C(kSidebar,238));g.FillRectangle(&nav,0.f,head,side,h-head-footer);
        Gdiplus::Pen divPen(C(kRule),1.f);g.DrawLine(&divPen,side,head,side,h-footer);
        for(int i=0;i<4;++i){
            float y=head+18+i*48;bool selected=v.section==i;
            if(selected){
                Gdiplus::GraphicsPath np;BuildRoundPath(np,11,y,side-22,40,8);
                Gdiplus::LinearGradientBrush nb(Gdiplus::PointF(11,y),Gdiplus::PointF(side-11,y),
                    Gdiplus::Color(72,99,102,241),Gdiplus::Color(28,56,189,248));
                g.FillPath(&nb,&np);
                StrokeRound(g,11.5f,y+0.5f,side-23.f,39.f,8.f,kIndigo,1.f,110);
            }else if(v.hover==NavAppearance+i){
                Round(g,11,y,side-22,40,8,kSoft);
            }
            Icon(g,i,21,y+10,selected?kSkyText:kMuted);
            Text(g,sections[i],49,y,side-57,40,12.5f,selected?kVioletText:kInk,selected);
            hit(11,y,side-22,40,NavAppearance+i,false);focus(11,y,side-22,40,NavAppearance+i);
        }
        Text(g,L"双泉 · 赫利孔极光\n点击即刻生效",21,h-footer-68,side-35,48,11.5f,kMuted);
    }else for(int i=0;i<4;++i){
        float width=(w-24)/4,x=12+i*width;bool selected=v.section==i;
        if(selected){Round(g,x,head+8,width-4,40,8,kCardActive);StrokeRound(g,x+0.5f,head+8.5f,width-5,39,8,kAccent,1.f,130);}
        Text(g,sections[i],x,head+8,width-4,40,12,selected?kVioletText:kInk,selected,true);
        hit(x,head+8,width-4,40,NavAppearance+i,false);focus(x,head+8,width-4,40,NavAppearance+i);
    }

    // 滚动内容区
    const auto clipped=g.Save();g.SetClip(Gdiplus::RectF(side,bodyTop,w-side,visible));
    v.scroll=(std::max)(0,(std::min)(v.maxScroll,v.scroll));const float origin=bodyTop+22-v.scroll/scale;float y=origin;
    Text(g,sections[(std::max)(0,(std::min)(3,v.section))],left,y,cw,30,21,kInk,true);y+=33;
    const wchar_t* descriptions[]={L"保留每套预设的材质、配色与专属特效；点击任意预设立即切换生效。",L"只保留有明确作用的输入设置，点击开关立即生效。",L"记住确认过的选择，随时查看和纠正。",L"版本、更新来源和维护入口放在一起。"};
    Text(g,descriptions[v.section],left,y,cw,26,12,kMuted);y+=42;

    if(v.section==0){
        Round(g,left,y,cw,108,11,kCard);
        DrawGlowCircle(g,left+cw*0.18f,y+54,110,99,102,241,34);
        DrawGlowCircle(g,left+cw*0.84f,y+54,105,56,189,248,26);
        StrokeRoundHelios(g,left+0.5f,y+0.5f,cw-1.f,107.f,11.f,1.2f,150);
        Text(g,L"当前预设",left+16,y+9,70,22,12,kMuted);
        Text(g,m.presetName,left+84,y+9,cw-206,22,13,kInk,true);
        if(m.preset==35){
            Round(g,right-108,y+10,92,20,10,RGB(28,28,62));
            StrokeRound(g,right-107.5f,y+10.5f,91,19,10,kIndigo,1.f,140);
            Text(g,L"D02 · 官方默认",right-108,y+10,92,20,10.5f,kSkyText,true,true);
        }
        Picture(g,m.preset,left+16,y+38,cw-32,56);
        y+=126;
        Text(g,L"候选字号",left,y,cw-240,24,13.5f,kInk,true);Text(g,L"所有预设可调，点击立即应用并保留缩放适配。",left,y+26,cw-225,30,12,kMuted);
        float bx=right-218;
        button(L"−",bx,y+6,32,FontMinus,false,m.font>14);
        button(std::to_wstring(m.font)+L" px",bx+40,y+6,76,m.actions.fontMenu);
        button(L"+",bx+124,y+6,32,FontPlus,false,m.font<36);
        button(L"重置",bx+164,y+6,54,FontReset);
        y+=72;Rule(g,left,y,cw);y+=16;
        constexpr int kPresetCount = (int)(sizeof(kPresetIds)/sizeof(kPresetIds[0]));
        Text(g,L"选择预设",left,y,cw-140,26,13.5f,kInk,true);Text(g,L"共 "+std::to_wstring(kPresetCount)+L" 套（点击即切）",right-140,y,140,26,11.5f,kMuted,false,true);y+=34;
        const int columns=cw>=620?3:2;float gap=10,tileW=(cw-gap*(columns-1))/columns;
        for(int i=0;i<kPresetCount;++i){
            float tx=left+(i%columns)*(tileW+gap),ty=y+(i/columns)*92;
            const int pid=kPresetIds[i];const int action=PresetBase+pid;const bool chosen=m.preset==pid;
            Round(g,tx,ty,tileW,82,10,chosen?kCardActive:(v.hover==action?kSoft:kCard));
            if(chosen)StrokeRoundHelios(g,tx+0.7f,ty+0.7f,tileW-1.4f,80.6f,10.f,1.5f,240);
            else StrokeRound(g,tx+0.5f,ty+0.5f,tileW-1.f,81.f,10.f,v.hover==action?kAccent:kBorder,1.f);
            Picture(g,pid,tx+10,ty+9,tileW-20,39);
            Text(g,kPresetTitles[i],tx+10,ty+50,tileW-56,24,12,chosen?kInk:RGB(214,211,236),chosen);
            if(pid==35){
                RoundHelios(g,tx+tileW-40,ty+53,30,18,5,1.f);
                Text(g,L"默认",tx+tileW-40,ty+53,30,18,10,RGB(255,255,255),true,true);
            }else if(chosen){
                Gdiplus::Pen p(C(kSky),1.9f);p.SetStartCap(Gdiplus::LineCapRound);p.SetEndCap(Gdiplus::LineCapRound);
                g.DrawLine(&p,tx+tileW-25,ty+62,tx+tileW-21,ty+66);g.DrawLine(&p,tx+tileW-21,ty+66,tx+tileW-14,ty+57);
            }
            hit(tx,ty,tileW,82,action);focus(tx,ty,tileW,82,action);
        }
        y+=((kPresetCount+columns-1)/columns)*92;
    }else if(v.section==1){
        Round(g,left,y,cw,74,10,kCard);StrokeRound(g,left+0.5f,y+0.5f,cw-1.f,73.f,10.f,kBorder,1.f);
        Text(g,L"成对标点智能匹配",left+16,y+12,cw-96,24,14,kInk,true);
        Text(g,L"默认开启。补齐右符号，再次输入时越过已有闭符。",left+16,y+38,cw-96,24,12,kMuted);
        toggleSwitch(right-54,y+26,m.punctuation,m.actions.punctuation);
        y+=94;Rule(g,left,y,cw);y+=22;
        Text(g,L"在同一处继续书写",left,y,cw,26,14,kInk,true);y+=34;
        Round(g,left,y,cw,76,10,kCard);StrokeRoundHelios(g,left+0.5f,y+0.5f,cw-1.f,75.f,10.f,1.2f,150);
        Text(g,L"「 继续书写 」",left+22,y,cw-44,76,23,kInk,true);y+=92;
        Text(g,L"配对、嵌套、选区包裹保留在同一功能内。全拼和标准简拼继续使用。",left,y,cw,42,12,kMuted);y+=58;
        Rule(g,left,y,cw);y+=22;Text(g,L"限时诊断",left,y,cw,26,14,kInk,true);y+=32;
        Text(g,L"只记录事件、耗时和错误码，不记录输入原文。默认关闭，5 分钟后自动停止。",left,y,cw,38,12,kMuted);y+=48;
        button(m.diagnosticActive?L"停止诊断":L"开始 5 分钟诊断",left,y,164,m.actions.diagnostic);
        Text(g,m.diagnosticText,left+178,y,cw-178,34,12,kMuted);y+=56;
    }else if(v.section==2){
        Round(g,left,y,cw,64,10,kCard);StrokeRound(g,left+0.5f,y+0.5f,cw-1.f,63.f,10.f,kBorder,1.f);
        Text(g,L"个人记忆留在本机。管理操作只影响个人偏好，不删除基础词库或已经输入的文字。",left+15,y+8,cw-30,48,12,kMuted);y+=84;
        Text(g,L"词条与读音",left,y,cw,26,14,kInk,true);y+=32;
        Text(g,L"搜索词条或拼音，查看个人偏好，按读音忘记词条、切分和相关搭配记忆。其他读音和词条保持。",left,y,cw,44,12,kMuted);y+=56;
        button(L"管理个人词条",left,y,154,m.actions.manage,true);button(L"打开数据目录",left+164,y,146,m.actions.openData);y+=60;Rule(g,left,y,cw);y+=22;
        Text(g,L"撤销上次学习",left,y,cw,26,14,kInk,true);y+=32;
        Text(g,L"在候选窗右键面板选择「撤销上次学习」。只撤回该次确认产生的个人记忆，保留已输入的文字。",left,y,cw,52,12,kMuted);y+=68;
        Rule(g,left,y,cw);y+=22;Text(g,L"备份与清空",left,y,cw,26,14,kInk,true);y+=30;
        Text(g,L"导入会合并个人词条。完整清空先备份解析、词条和搭配三类记忆；备份失败不开始清空。",left,y,cw,48,12,kMuted);y+=58;
        const float bw=(cw-18)/3;button(L"导入词表",left,y,bw,m.actions.importWords);button(L"导出个人词条",left+bw+9,y,bw,m.actions.exportWords);button(L"备份并清空",left+2*(bw+9),y,bw,m.actions.clear);y+=60;
    }else{
        Text(g,L"Mnemosyne",left,y,216,38,28,kInk,true);Text(g,L"v"+m.version,left+206,y+7,180,30,12.5f,kSkyText,true);y+=42;
        Text(g,L"Windows 10/11 双架构中文拼音输入法  ·  双泉徽标 × 赫利孔极光液",left,y,cw,24,12,kMuted);y+=40;
        if(m.updateDownloading){
            Round(g,left,y,cw,108,11,kCard);StrokeRoundHelios(g,left+0.5f,y+0.5f,cw-1.f,107.f,11.f,1.2f,190);
            Text(g,L"正在更新至 "+m.updateVersion,left+16,y+12,cw-140,24,14,kInk,true);
            Text(g,std::to_wstring((std::max)(0,(std::min)(100,m.updatePercent)))+L"%",right-68,y+12,52,24,13,kSkyText,true,true);
            float barX=left+16,barY=y+44,barW=cw-32,barH=10;
            Round(g,barX,barY,barW,barH,5,kTrack);
            float fw=barW*(float)(std::max)(0,(std::min)(100,m.updatePercent))/100.f;
            if(fw>2.f)RoundHelios(g,barX,barY,(std::max)(10.f,fw),barH,5,1.f);
            Text(g,m.updateProgressText.empty()?m.updateText:m.updateProgressText,left+16,y+64,cw-134,26,12,kMuted);
            button(L"取消下载",right-108,y+60,92,CancelUpdate,false,true,34);
            y+=124;
        }else if(m.canOneClickUpdate){
            const bool hasNotes=!m.updateNotes.empty();const float cardH=hasNotes?148.f:98.f;
            Round(g,left,y,cw,cardH,11,kCard);StrokeRoundHelios(g,left+0.5f,y+0.5f,cw-1.f,cardH-1.f,11.f,1.2f,190);
            std::wstring hdr=L"发现新版本 "+m.updateVersion;if(!m.updateSizeText.empty())hdr+=L"  ·  "+m.updateSizeText;
            Text(g,hdr,left+16,y+12,cw-32,24,14,kSkyText,true);
            if(hasNotes){
                Gdiplus::Font nf(L"Microsoft YaHei UI",12.f,Gdiplus::FontStyleRegular,Gdiplus::UnitPixel);
                Gdiplus::SolidBrush nb(C(kInk));Gdiplus::StringFormat nfmt;
                nfmt.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
                g.DrawString(m.updateNotes.c_str(),(INT)m.updateNotes.size(),&nf,Gdiplus::RectF(left+16,y+40,cw-32,52),&nfmt,&nb);
            }else{
                Text(g,L"点击「立即更新」将自动下载安装包、校验 SHA256 并无缝覆盖升级。",left+16,y+38,cw-32,22,12,kInk);
            }
            const float btnY=y+cardH-46.f;
            button(L"立即更新",left+16,btnY,132,InstallUpdate,true,true,34);
            button(L"打开发布页",left+158,btnY,112,OpenRelease,false,true,34);
            button(L"跳过此版本",left+280,btnY,104,SkipUpdate,false,true,34);
            y+=cardH+16.f;
        }
        Text(g,L"自动检查更新",left,y,cw-70,26,14,kInk,true);Text(g,L"每天后台静默检查一次，发现新版弹窗提示并支持一键升级。",left,y+28,cw-70,34,12,kMuted);
        toggleSwitch(right-43,y+18,m.automatic,AutoUpdates);y+=78;Rule(g,left,y,cw);y+=20;
        Text(g,L"发布仓库",left,y,cw-140,25,14,kInk,true);Text(g,m.repository.empty()?L"尚未配置仓库":L"已配置来源",right-132,y,132,25,12,kMuted,false,true);y+=34;
        Round(g,left,y,cw,38,7,kInputBg);StrokeRound(g,left+0.5f,y+0.5f,cw-1.f,37.f,7.f,kBorder,1.f);
        hit(left,y,cw,38,RepoEdit);focus(left,y,cw,38,RepoEdit);
        v.repositoryRect={int((left+10)*scale),int((y+7)*scale),int((right-10)*scale),int((y+31)*scale)};y+=46;
        Text(g,L"默认连接官方 GitHub 仓库，支持自定义替换；不发送任何输入或词库数据。",left,y,cw,36,12,kMuted);y+=46;
        const float bw=(cw-18)/3;button(L"保存仓库",left,y,bw,RepoSave);button(m.updateBusy?L"正在检查…":L"检查更新",left+bw+9,y,bw,CheckUpdates,true,!m.updateBusy);button(L"打开发布页",left+2*(bw+9),y,bw,OpenRelease,false,m.hasRelease);y+=48;
        Text(g,m.updateText,left,y,cw,42,12,kMuted);y+=56;Rule(g,left,y,cw);y+=20;
        Text(g,L"维护与兼容",left,y,cw,26,14,kInk,true);y+=30;
        Text(g,L"沿用原 TSF 身份、个人数据目录与配置，覆盖升级或更换安装目录均不丢失个人记忆与设置。",left,y,cw,44,12,kMuted);y+=56;
        button(m.installed?L"重新安装 / 修复":L"安装输入法",left,y,(cw-9)/2,m.actions.install,true);
        button(L"打开安装目录",left+(cw+9)/2,y,(cw-9)/2,m.actions.openInstall);y+=44;
        button(L"重新检测状态",left,y,(cw-9)/2,m.actions.refresh);
        button(L"安全卸载",left+(cw+9)/2,y,(cw-9)/2,m.actions.uninstall);y+=54;
        Text(g,m.installed?L"检测到当前用户安装记录。":L"未检测到当前用户安装记录。",left,y,cw,28,12,kMuted);y+=36;
    }

    const float contentHeight=y-origin+24;v.maxScroll=(std::max)(0,int((contentHeight-visible+24)*scale));
    v.scroll=(std::min)(v.maxScroll,v.scroll);g.Restore(clipped);
    if(v.maxScroll>0){float track=visible-12,thumb=(std::max)(28.f,track*visible/(visible+v.maxScroll/scale));
        float ty=bodyTop+6+(track-thumb)*v.scroll/v.maxScroll;Round(g,w-8,ty,4,thumb,2,kBorder);
        v.thumb={int((w-14)*scale),int(ty*scale),pixelWidth,int((ty+thumb)*scale)};
    }else v.thumb={};

    // 底部栏（已按审核移除「保存并应用」按钮，所有切换即时保存生效）
    Gdiplus::SolidBrush footerBrush(C(kSurface,248));g.FillRectangle(&footerBrush,0.f,h-footer,w,footer);Rule(g,0,h-footer,w);
    Text(g,m.notice.empty()?L"预设、字号与标点切换即时生效并自动保存。":m.notice,22,h-footer+10,w-130,36,12,m.notice.empty()?kMuted:kSkyText);
    button(L"关闭",w-90,h-footer+11,68,m.actions.close,false,true,34);hit(w-90,h-footer+11,68,34,m.actions.close,false);

    // 顶部双泉极光 2px 细线
    DrawAuroraEdge(g,w,2.f);
    }
    BitBlt(destination,0,0,pixelWidth,pixelHeight,dc,0,0,SRCCOPY);SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
}
}
