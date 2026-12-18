// Approved Mnemosyne settings, round-2: native Win32/GDI+ view only.
// No configuration, installed data, diagnostics or network is read here.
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
    int preset=17,font=14; bool punctuation=true,installed=false,diagnosticActive=false,automatic=false,updateBusy=false,hasRelease=false;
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
inline constexpr int kPresetIds[]={8,10,11,17,18,19,25,26,27,28,29,30,31,32,33,34};
inline constexpr const wchar_t* kPresetTitles[]={L"字符故障",L"分形脉冲",L"液态玻璃",L"酸性切片",L"波普艺术",L"合成波",L"Dot Field",L"Micro Slats",L"液态光学",L"电子墨水屏",L"瑞士网格",L"磁针场",L"有序抖动场",L"水下焦散",L"测绘等高线",L"半调印刷"};
inline constexpr COLORREF kSurface=RGB(248,250,247),kInk=RGB(36,49,40),kMuted=RGB(82,97,84),kAccent=RGB(59,100,52);
inline Gdiplus::Color C(COLORREF c,BYTE alpha=255){return Gdiplus::Color(alpha,GetRValue(c),GetGValue(c),GetBValue(c));}
inline void Round(Gdiplus::Graphics& g,float x,float y,float w,float h,float radius,COLORREF color){
    if(w<=0||h<=0)return;const float r=(std::min)(radius,(std::min)(w,h)/2),d=r*2;
    Gdiplus::GraphicsPath path;path.AddArc(x,y,d,d,180,90);path.AddArc(x+w-d,y,d,d,270,90);
    path.AddArc(x+w-d,y+h-d,d,d,0,90);path.AddArc(x,y+h-d,d,d,90,90);path.CloseFigure();
    Gdiplus::SolidBrush brush(C(color));g.FillPath(&brush,&path);
}
inline void Text(Gdiplus::Graphics& g,const std::wstring& text,float x,float y,float w,float h,float size=13,
                 COLORREF color=kInk,bool bold=false,bool center=false){
    Gdiplus::Font font(L"Microsoft YaHei UI",size,bold?Gdiplus::FontStyleBold:Gdiplus::FontStyleRegular,Gdiplus::UnitPixel);
    Gdiplus::SolidBrush brush(C(color));Gdiplus::StringFormat format;
    format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    if(center)format.SetAlignment(Gdiplus::StringAlignmentCenter);
    g.DrawString(text.c_str(),(INT)text.size(),&font,Gdiplus::RectF(x,y,w,h),&format,&brush);
}
inline void Rule(Gdiplus::Graphics& g,float x,float y,float w){Gdiplus::Pen p(C(RGB(204,215,200)),1);g.DrawLine(&p,x,y,x+w,y);}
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
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    g.DrawImage(image,Gdiplus::RectF(x,y+(h-image->GetHeight()*ratio)/2,image->GetWidth()*ratio,image->GetHeight()*ratio));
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
    Gdiplus::Graphics g(dc);g.Clear(C(kSurface));g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);g.ScaleTransform(scale,scale);
    const float w=pixelWidth/scale,h=pixelHeight/scale,head=55,footer=62;
    const bool compact=w<640;const float side=compact?0:(w<780?154:182),bodyTop=head+(compact?58:0),bodyBottom=h-footer;
    const float left=side+(compact?20.f:28.f),right=w-28,cw=right-left,visible=(std::max)(80.f,bodyBottom-bodyTop);
    v.hits.clear();v.repositoryRect={};v.viewport={int(side*scale),int(bodyTop*scale),pixelWidth,int(bodyBottom*scale)};v.viewportHeight=int(visible*scale);
    auto hit=[&](float x,float y,float width,float height,int action,bool clip=true){
        if(!action)return;RECT r{int(x*scale),int(y*scale),int((x+width)*scale),int((y+height)*scale)};
        if(clip){RECT intersect{};if(!IntersectRect(&intersect,&r,&v.viewport))return;r=intersect;}
        v.hits.push_back({r,action});
    };
    auto focus=[&](float x,float y,float width,float height,int action){if(action&&v.focus==action){Gdiplus::Pen p(C(kAccent),1.5f);p.SetDashStyle(Gdiplus::DashStyleDot);g.DrawRectangle(&p,x+2,y+2,width-4,height-4);}};
    auto button=[&](const std::wstring& label,float x,float y,float width,int action,bool primary=false,bool enabled=true,float height=36){
        const bool over=action==v.hover,down=action==v.pressed;COLORREF background=primary?kAccent:RGB(237,241,235);
        if(enabled&&over)background=primary?RGB(45,81,39):RGB(228,235,225);if(enabled&&down)background=RGB(216,231,209);
        Round(g,x,y,width,height,7,background);Text(g,label,x+8,y,width-16,height,12,enabled?(primary? kSurface:kInk):kMuted,false,true);
        if(enabled){hit(x,y,width,height,action);focus(x,y,width,height,action);}
    };
    // Approved chorus-violet mark; typography and settings layout stay intact.
    BrandMark(g,22,16,23);
    Text(g,L"Nemesis",55,0,165,head,18,kInk,true);Text(g,L"设置",220,0,80,head,12,kMuted);
    button(L"−",w-96,8,36,m.actions.minimize,false,true,36);hit(w-96,8,36,36,m.actions.minimize,false);
    button(L"×",w-52,8,36,m.actions.close,false,true,36);hit(w-52,8,36,36,m.actions.close,false);
    Rule(g,0,head,w);
    const wchar_t* sections[]={L"外观与预设",L"输入与标点",L"个人记忆",L"关于与更新"};
    if(!compact){Gdiplus::SolidBrush nav(C(RGB(240,243,238)));g.FillRectangle(&nav,0.f,head,side,h-head-footer);
        for(int i=0;i<4;++i){float y=head+20+i*48;bool selected=v.section==i;
            if(selected||v.hover==NavAppearance+i)Round(g,11,y,side-22,42,7,selected?RGB(226,238,220):RGB(228,235,225));
            Icon(g,i,21,y+11,selected?kAccent:kMuted);Text(g,sections[i],49,y,side-57,42,12,selected?kAccent:kInk,selected);
            hit(11,y,side-22,42,NavAppearance+i,false);focus(11,y,side-22,42,NavAppearance+i);}
        Text(g,L"固定配色\n特效随预设绑定",21,h-footer-75,side-35,56,12,kMuted);
    }else for(int i=0;i<4;++i){float width=(w-24)/4,x=12+i*width;bool selected=v.section==i;
        if(selected)Round(g,x,head+8,width-4,40,7,RGB(226,238,220));Text(g,sections[i],x,head+8,width-4,40,12,selected?kAccent:kInk,selected,true);
        hit(x,head+8,width-4,40,NavAppearance+i,false);focus(x,head+8,width-4,40,NavAppearance+i);}
    // The content alone scrolls; footer, title and navigation stay readable.
    const auto clipped=g.Save();g.SetClip(Gdiplus::RectF(side,bodyTop,w-side,visible));
    v.scroll=(std::max)(0,(std::min)(v.maxScroll,v.scroll));const float origin=bodyTop+24-v.scroll/scale;float y=origin;
    Text(g,sections[(std::max)(0,(std::min)(3,v.section))],left,y,cw,30,21,kInk,true);y+=33;
    const wchar_t* descriptions[]={L"保留每套预设的材质、配色和专属特效。",L"只保留有明确作用的输入设置。",L"记住确认过的选择，随时查看和纠正。",L"版本、更新来源和维护入口放在一起。"};
    Text(g,descriptions[v.section],left,y,cw,30,12,kMuted);y+=47;
    if(v.section==0){
        Round(g,left,y,cw,106,10,RGB(228,234,225));Text(g,L"当前预设",left+16,y+8,85,22,12,kMuted);
        Text(g,m.presetName,left+102,y+8,cw-116,22,12,kInk,true);Picture(g,m.preset,left+16,y+37,cw-32,54);y+=125;
        Text(g,L"候选字号",left,y,cw-240,24,13,kInk,true);Text(g,L"所有预设可调，保留系统缩放适配。",left,y+26,cw-225,38,12,kMuted);
        float bx=right-218;button(L"−",bx,y+6,32,FontMinus,false,m.font>14);button(std::to_wstring(m.font)+L" px",bx+40,y+6,76,m.actions.fontMenu);
        button(L"+",bx+124,y+6,32,FontPlus,false,m.font<36);button(L"重置",bx+164,y+6,54,FontReset);y+=76;Rule(g,left,y,cw);y+=17;
        constexpr int kPresetCount = (int)(sizeof(kPresetIds)/sizeof(kPresetIds[0]));
        Text(g,L"选择预设",left,y,cw-130,26,13,kInk,true);Text(g,std::to_wstring(kPresetCount)+L" 套现有预设",right-120,y,120,26,12,kMuted,false,true);y+=35;
        const int columns=cw>=620?3:2;float gap=9,tileW=(cw-gap*(columns-1))/columns;
        for(int i=0;i<kPresetCount;++i){float tx=left+(i%columns)*(tileW+gap),ty=y+(i/columns)*91;const int action=PresetBase+kPresetIds[i];const bool chosen=m.preset==kPresetIds[i];
            Round(g,tx,ty,tileW,82,10,chosen?RGB(226,238,220):(v.hover==action?RGB(228,235,225):RGB(237,241,235)));
            if(chosen){Gdiplus::Pen p(C(kAccent),1.f);g.DrawRectangle(&p,tx+1,ty+1,tileW-2,80.f);}
            Picture(g,kPresetIds[i],tx+10,ty+9,tileW-20,39);Text(g,kPresetTitles[i],tx+10,ty+50,tileW-42,24,12,kInk,true);
            if(chosen){Gdiplus::Pen p(C(kAccent),1.7f);g.DrawLine(&p,tx+tileW-26,ty+62,tx+tileW-22,ty+66);g.DrawLine(&p,tx+tileW-22,ty+66,tx+tileW-15,ty+57);}
            hit(tx,ty,tileW,82,action);focus(tx,ty,tileW,82,action);
        }y+=((kPresetCount+columns-1)/columns)*91;
    }else if(v.section==1){
        Text(g,L"成对标点智能匹配",left,y,cw-80,26,14,kInk,true);Text(g,L"默认开启。补齐右符号，再次输入时越过已有闭符。",left,y+31,cw-80,48,12,kMuted);
        float tx=right-43;Round(g,tx,y+11,36,21,11,m.punctuation?kAccent:RGB(166,176,161));Round(g,tx+(m.punctuation?18:3),y+14,15,15,8,RGB(255,255,255));
        hit(tx-8,y,52,44,m.actions.punctuation);focus(tx-8,y,52,44,m.actions.punctuation);y+=95;Rule(g,left,y,cw);y+=25;
        Text(g,L"在同一处继续书写",left,y,cw,26,14,kInk,true);y+=34;Round(g,left,y,cw,76,10,RGB(237,241,235));Text(g,L"「 继续书写 」",left+20,y,cw-40,76,23,kInk);y+=92;
        Text(g,L"配对、嵌套、选区包裹保留在同一功能内。",left,y,cw,28,12,kMuted);y+=40;
        Text(g,L"全拼和标准简拼继续使用。输入习惯、拼音模糊音、排版方向和每页候选数不再提供设置；个人词语偏好另列管理。",left,y,cw,65,12,kMuted);y+=82;
        Rule(g,left,y,cw);y+=25;Text(g,L"限时诊断",left,y,cw,26,14,kInk,true);y+=32;
        Text(g,L"只记录事件、耗时和错误码，不记录输入原文。默认关闭，5 分钟后自动停止。",left,y,cw,48,12,kMuted);y+=55;
        button(m.diagnosticActive?L"停止诊断":L"开始 5 分钟诊断",left,y,164,m.actions.diagnostic);
        Text(g,m.diagnosticText,left+178,y,cw-178,40,12,kMuted);y+=60;
    }else if(v.section==2){
        Round(g,left,y,cw,66,8,RGB(237,241,235));Text(g,L"个人记忆留在本机。管理操作只影响个人偏好，不删除基础词库或已经输入的文字。",left+15,y+8,cw-30,50,12,kMuted);y+=89;
        Text(g,L"词条与读音",left,y,cw,26,14,kInk,true);y+=32;
        Text(g,L"搜索词条或拼音，查看个人偏好，按读音忘记词条、切分和相关搭配记忆。其他读音和词条保持。",left,y,cw,50,12,kMuted);y+=60;
        button(L"管理个人词条",left,y,154,m.actions.manage,true);button(L"打开数据目录",left+164,y,146,m.actions.openData);y+=65;Rule(g,left,y,cw);y+=24;
        Text(g,L"撤销上次学习",left,y,cw,26,14,kInk,true);y+=33;
        Text(g,L"在候选窗右键面板选择「撤销上次学习」。只撤回该次确认产生的个人记忆，保留已输入的文字。这里不跨应用猜测或撤销其他输入会话。",left,y,cw,66,12,kMuted);y+=90;
        Rule(g,left,y,cw);y+=24;Text(g,L"备份与清空",left,y,cw,26,14,kInk,true);y+=31;
        Text(g,L"导入会合并个人词条。完整清空先备份解析、词条和搭配三类记忆；备份失败不开始清空，部分失败会逐项反馈。",left,y,cw,55,12,kMuted);y+=65;
        const float bw=(cw-18)/3;button(L"导入词表",left,y,bw,m.actions.importWords);button(L"导出个人词条",left+bw+9,y,bw,m.actions.exportWords);button(L"备份并清空",left+2*(bw+9),y,bw,m.actions.clear);y+=63;
    }else{
        Text(g,L"Nemesis",left,y,cw,38,28,kInk,true);y+=42;Text(g,L"Windows 中文输入法  ·  v"+m.version,left,y,cw,26,12,kMuted);y+=44;
        if(m.updateDownloading){
            Round(g,left,y,cw,108,10,RGB(230,242,226));
            {Gdiplus::Pen bp(C(RGB(174,205,168)),1.f);g.DrawRectangle(&bp,left+0.5f,y+0.5f,cw-1.f,107.f);}
            Text(g,L"正在更新至 "+m.updateVersion,left+16,y+12,cw-140,24,14,kInk,true);
            Text(g,std::to_wstring((std::max)(0,(std::min)(100,m.updatePercent)))+L"%",right-68,y+12,52,24,13,kAccent,true,true);
            float barX=left+16,barY=y+44,barW=cw-32,barH=10;
            Round(g,barX,barY,barW,barH,5,RGB(210,224,206));
            float fw=barW*(float)(std::max)(0,(std::min)(100,m.updatePercent))/100.f;
            if(fw>2.f)Round(g,barX,barY,(std::max)(10.f,fw),barH,5,kAccent);
            Text(g,m.updateProgressText.empty()?m.updateText:m.updateProgressText,left+16,y+64,cw-134,26,12,kMuted);
            button(L"取消下载",right-108,y+60,92,CancelUpdate,false,true,34);
            y+=124;
        }else if(m.canOneClickUpdate){
            const bool hasNotes=!m.updateNotes.empty();
            const float cardH=hasNotes?148.f:98.f;
            Round(g,left,y,cw,cardH,10,RGB(230,242,226));
            {Gdiplus::Pen bp(C(RGB(174,205,168)),1.f);g.DrawRectangle(&bp,left+0.5f,y+0.5f,cw-1.f,cardH-1.f);}
            std::wstring hdr=L"发现新版本 "+m.updateVersion;
            if(!m.updateSizeText.empty())hdr+=L"  ·  "+m.updateSizeText;
            Text(g,hdr,left+16,y+12,cw-32,24,14,kAccent,true);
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
        Text(g,L"自动检查更新",left,y,cw-70,26,14,kInk,true);Text(g,L"每天后台静默检查一次，发现新版弹窗提示并支持一键升级。",left,y+30,cw-70,40,12,kMuted);
        float tx=right-43;Round(g,tx,y+11,36,21,11,m.automatic?kAccent:RGB(166,176,161));Round(g,tx+(m.automatic?18:3),y+14,15,15,8,RGB(255,255,255));
        hit(tx-8,y,52,44,AutoUpdates);focus(tx-8,y,52,44,AutoUpdates);y+=86;Rule(g,left,y,cw);y+=22;
        Text(g,L"发布仓库",left,y,cw-140,25,14,kInk,true);Text(g,m.repository.empty()?L"尚未配置仓库":L"已配置来源",right-132,y,132,25,12,kMuted,false,true);y+=35;
        // An ordinary native EDIT is positioned in this rect by the adapter.
        Round(g,left,y,cw,38,6,RGB(255,255,255));hit(left,y,cw,38,RepoEdit);focus(left,y,cw,38,RepoEdit);
        v.repositoryRect={int((left+10)*scale),int((y+7)*scale),int((right-10)*scale),int((y+31)*scale)};y+=47;
        Text(g,L"默认连接官方 GitHub 仓库，支持自定义替换；不发送任何输入或词库数据。",left,y,cw,43,12,kMuted);y+=53;
        const float bw=(cw-18)/3;button(L"保存仓库",left,y,bw,RepoSave);button(m.updateBusy?L"正在检查…":L"检查更新",left+bw+9,y,bw,CheckUpdates,true,!m.updateBusy);button(L"打开发布页",left+2*(bw+9),y,bw,OpenRelease,false,m.hasRelease);y+=47;
        Text(g,m.updateText,left,y,cw,52,12,kMuted);y+=66;Rule(g,left,y,cw);y+=23;
        Text(g,L"维护与兼容",left,y,cw,26,14,kInk,true);y+=31;
        Text(g,L"沿用原 TSF 身份、个人数据目录与配置，覆盖升级或更换安装目录均不丢失个人记忆与设置。",left,y,cw,52,12,kMuted);y+=62;
        button(m.installed?L"重新安装 / 修复":L"安装输入法",left,y,(cw-9)/2,m.actions.install,true);
        button(L"打开安装目录",left+(cw+9)/2,y,(cw-9)/2,m.actions.openInstall);y+=45;
        button(L"重新检测状态",left,y,(cw-9)/2,m.actions.refresh);
        button(L"安全卸载",left+(cw+9)/2,y,(cw-9)/2,m.actions.uninstall);y+=62;
        Text(g,m.installed?L"检测到当前用户安装记录。":L"未检测到当前用户安装记录。",left,y,cw,28,12,kMuted);y+=38;
    }
    const float contentHeight=y-origin+24;v.maxScroll=(std::max)(0,int((contentHeight-visible+24)*scale));
    v.scroll=(std::min)(v.maxScroll,v.scroll);g.Restore(clipped);
    if(v.maxScroll>0){float track=visible-12,thumb=(std::max)(28.f,track*visible/(visible+v.maxScroll/scale));
        float ty=bodyTop+6+(track-thumb)*v.scroll/v.maxScroll;Round(g,w-8,ty,4,thumb,2,RGB(166,180,161));
        v.thumb={int((w-14)*scale),int(ty*scale),pixelWidth,int((ty+thumb)*scale)};
    }else v.thumb={};
    // Dedicated footer avoids cropped save actions at any scroll position.
    Gdiplus::SolidBrush footerBrush(C(kSurface));g.FillRectangle(&footerBrush,0.f,h-footer,w,footer);Rule(g,0,h-footer,w);
    Text(g,m.notice.empty()?L"预设、字号与标点设置保存后生效。":m.notice,22,h-footer+10,w-250,42,12,kMuted);
    button(L"保存并应用",w-216,h-footer+13,122,m.actions.save,true);hit(w-216,h-footer+13,122,36,m.actions.save,false);
    button(L"关闭",w-84,h-footer+13,62,m.actions.close);hit(w-84,h-footer+13,62,36,m.actions.close,false);
    }
    BitBlt(destination,0,0,pixelWidth,pixelHeight,dc,0,0,SRCCOPY);SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
}
}
