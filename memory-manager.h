#pragma once
#include "settings-memory.h"
#include "brand-icons.h"
#include <commctrl.h>
#include <memory>
#pragma comment(lib, "comctl32.lib")

namespace imemanager {
inline std::string Utf8(const std::wstring& text) {
    const int count = WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr, nullptr);
    std::string out(count, 0);
    if (count) WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), &out[0], count, nullptr, nullptr);
    return out;
}
enum { Search=601, List=602, Refresh=603, Forget=604, Close=605, Previous=606, Next=607 };
struct State {
    std::string path;
    std::vector<py::memory::Entry> entries;
    size_t offset=0, total=0;
    bool standalone=false, readable=false;
    int dpi=96;
    HFONT font=nullptr;
    HWND search=nullptr, list=nullptr, status=nullptr, forget=nullptr, previous=nullptr, next=nullptr;
    HBRUSH background=CreateSolidBrush(RGB(248,250,247));
    ~State(){ if(font)DeleteObject(font); if(background)DeleteObject(background); }
    int S(int value) const {return MulDiv(value,dpi,96);}
};
inline std::wstring Text(HWND control) {
    const int count=GetWindowTextLengthW(control);
    std::wstring text(count+1,0); GetWindowTextW(control,&text[0],count+1); text.resize(count); return text;
}
inline bool Reload(State& state) {
    state.readable=false;
    std::vector<py::memory::Entry> next; size_t total=0;
    if (!py::memory::ReadEntries(state.path,2,next,Utf8(Text(state.search)),state.offset,100,&total)) {
        SetWindowTextW(state.status,L"记忆正在被其他程序更新，或文件不可读。请稍后刷新。");
        EnableWindow(state.forget,FALSE);
        return false;
    }
    if(total&&state.offset>=total) {
        state.offset=((total-1)/100)*100;
        return Reload(state);
    }
    if(!total)state.offset=0;
    state.readable=true;
    state.entries=std::move(next); state.total=total;
    ListView_DeleteAllItems(state.list);
    for(size_t i=0;i<state.entries.size();++i) {
        const auto& row=state.entries[i]; if(row.fields.size()!=2)continue;
        std::wstring values[]={py::memory::Wide(row.fields[1]),py::memory::Wide(row.fields[0]),
                              std::to_wstring(row.strong),std::to_wstring(row.weak)};
        LVITEMW item{}; item.mask=LVIF_TEXT; item.iItem=(int)i; item.pszText=&values[0][0];
        SendMessageW(state.list,LVM_INSERTITEMW,0,reinterpret_cast<LPARAM>(&item));
        for(int col=1;col<4;++col) { LVITEMW value{};value.iSubItem=col;value.pszText=&values[col][0];SendMessageW(state.list,LVM_SETITEMTEXTW,i,reinterpret_cast<LPARAM>(&value)); }
    }
    std::wstring text=total ? L"第 "+std::to_wstring(state.offset+1)+L"–"+
        std::to_wstring(state.offset+state.entries.size())+L" 条，共 "+std::to_wstring(total)+L" 条读音记忆"
        : L"没有匹配的个人词条。刚确认的词会在保存后出现。";
    SetWindowTextW(state.status,text.c_str());
    EnableWindow(state.previous,state.offset>0);
    EnableWindow(state.next,state.offset+state.entries.size()<total);
    EnableWindow(state.forget,FALSE);
    return true;
}
inline void Layout(HWND window, State& state) {
    RECT rect{};GetClientRect(window,&rect);const int pad=state.S(20), width=rect.right, height=rect.bottom;
    auto move=[&](int id,int x,int y,int w,int h){MoveWindow(GetDlgItem(window,id),x,y,(std::max)(1,w),(std::max)(1,h),TRUE);};
    move(610,pad,state.S(16),width-pad*2,state.S(25));
    move(611,pad,state.S(47),width-pad*2,state.S(34));
    move(613,pad,state.S(96),state.S(128),state.S(24));
    move(Search,pad+state.S(128),state.S(90),width-pad*2-state.S(218),state.S(32));
    move(Refresh,width-pad-state.S(80),state.S(90),state.S(80),state.S(32));
    move(List,pad,state.S(134),width-pad*2,height-state.S(240));
    move(612,pad,height-state.S(94),width-pad*2,state.S(22));
    move(Previous,pad,height-state.S(54),state.S(72),state.S(32));
    move(Next,pad+state.S(80),height-state.S(54),state.S(72),state.S(32));
    move(Forget,width-pad-state.S(244),height-state.S(54),state.S(156),state.S(32));
    move(Close,width-pad-state.S(80),height-state.S(54),state.S(80),state.S(32));
    const int available=width-pad*2-state.S(22);
    for(int col=0;col<4;++col)ListView_SetColumnWidth(state.list,col,available*(col<2?32:18)/100);
}
inline LRESULT CALLBACK WindowProc(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    auto* state=reinterpret_cast<State*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_NCCREATE) {
        auto* owner=static_cast<std::unique_ptr<State>*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        state=owner->release();
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(state));
    }
    if(!state)return DefWindowProcW(window,message,wp,lp);
    switch(message) {
    case WM_CREATE: {
        state->dpi=(int)GetDpiForWindow(window);
        mnbrand::ApplyWindowIcons(window,GetModuleHandleW(nullptr),state->dpi);
        state->font=CreateFontW(-state->S(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        auto child=[&](const wchar_t* klass,const wchar_t* text,int id,DWORD style){
            HWND handle=CreateWindowExW(0,klass,text,WS_CHILD|WS_VISIBLE|style,0,0,1,1,window,
                reinterpret_cast<HMENU>((INT_PTR)id),GetModuleHandleW(nullptr),nullptr);
            SendMessageW(handle,WM_SETFONT,reinterpret_cast<WPARAM>(state->font),TRUE);return handle;
        };
        child(L"STATIC",L"个人词条记忆",610,0);
        child(L"STATIC",L"忘记读音会重置词条、相关拼音切分和右词搭配偏好。基础词库、其他完整读音与已输入文字保留。",611,0);
        child(L"STATIC",L"搜索词条或拼音",613,0);
        state->search=child(L"EDIT",L"",Search,WS_TABSTOP|ES_AUTOHSCROLL|WS_BORDER);
        SendMessageW(state->search,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(L"搜索词条或拼音"));
        child(L"BUTTON",L"刷新",Refresh,WS_TABSTOP|BS_PUSHBUTTON);
        state->list=child(WC_LISTVIEWW,L"",List,WS_TABSTOP|LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS|WS_BORDER);
        ListView_SetExtendedListViewStyle(state->list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
        ListView_SetBkColor(state->list,RGB(255,255,255)); ListView_SetTextBkColor(state->list,RGB(255,255,255));
        ListView_SetTextColor(state->list,RGB(36,49,40));
        const wchar_t* names[]={L"词条",L"读音",L"主动选择",L"默认接受"};
        for(int i=0;i<4;++i){LVCOLUMNW column{};column.mask=LVCF_TEXT|LVCF_WIDTH;column.pszText=const_cast<wchar_t*>(names[i]);column.cx=state->S(120);SendMessageW(state->list,LVM_INSERTCOLUMNW,i,reinterpret_cast<LPARAM>(&column));}
        state->status=child(L"STATIC",L"",612,0);
        state->previous=child(L"BUTTON",L"上一页",Previous,WS_TABSTOP|BS_PUSHBUTTON);
        state->next=child(L"BUTTON",L"下一页",Next,WS_TABSTOP|BS_PUSHBUTTON);
        state->forget=child(L"BUTTON",L"忘记此读音记忆",Forget,WS_TABSTOP|BS_PUSHBUTTON);
        child(L"BUTTON",L"关闭",Close,WS_TABSTOP|BS_PUSHBUTTON);
        Layout(window,*state);Reload(*state);return 0;
    }
    case WM_SIZE: if(state->list)Layout(window,*state);return 0;
    case WM_GETMINMAXINFO: {
        auto* info=reinterpret_cast<MINMAXINFO*>(lp);info->ptMinTrackSize={state->S(640),state->S(420)};return 0;
    }
    case WM_DPICHANGED: {
        state->dpi=HIWORD(wp);
        mnbrand::ApplyWindowIcons(window,GetModuleHandleW(nullptr),state->dpi);
        if(state->font)DeleteObject(state->font);
        state->font=CreateFontW(-state->S(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        for(HWND child=GetWindow(window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(state->font),TRUE);
        const auto* rect=reinterpret_cast<RECT*>(lp);SetWindowPos(window,nullptr,rect->left,rect->top,rect->right-rect->left,rect->bottom-rect->top,SWP_NOACTIVATE|SWP_NOZORDER);Layout(window,*state);return 0;
    }
    case WM_CTLCOLORSTATIC: case WM_CTLCOLOREDIT:
        SetTextColor(reinterpret_cast<HDC>(wp),RGB(36,49,40));
        SetBkColor(reinterpret_cast<HDC>(wp),RGB(248,250,247));return reinterpret_cast<LRESULT>(state->background);
    case WM_ERASEBKGND: {RECT r;GetClientRect(window,&r);FillRect(reinterpret_cast<HDC>(wp),&r,state->background);return 1;}
    case WM_NOTIFY: {
        const auto* header=reinterpret_cast<NMHDR*>(lp);
        if(header->idFrom==List&&header->code==LVN_ITEMCHANGED)EnableWindow(state->forget,state->readable&&ListView_GetNextItem(state->list,-1,LVNI_SELECTED)>=0);
        return 0;
    }
    case WM_TIMER: if(wp==Search){KillTimer(window,Search);state->offset=0;Reload(*state);}return 0;
    case WM_COMMAND: {
        const int id=LOWORD(wp);
        if(id==Search&&HIWORD(wp)==EN_CHANGE){SetTimer(window,Search,180,nullptr);return 0;}
        if(id==Close||id==IDCANCEL){DestroyWindow(window);return 0;}
        if(id==Refresh){state->offset=0;Reload(*state);return 0;}
        if(id==Previous||id==Next){if(id==Previous)state->offset=state->offset>=100?state->offset-100:0;else if(state->offset+100<state->total)state->offset+=100;Reload(*state);return 0;}
        if(id==Forget) {
            if(!state->readable)return 0;
            const int selected=ListView_GetNextItem(state->list,-1,LVNI_SELECTED);
            if(selected<0||selected>=(int)state->entries.size())return 0;
            const auto entry=state->entries[selected];
            const auto question=L"忘记「"+py::memory::Wide(entry.fields[1])+L"」的「"+py::memory::Wide(entry.fields[0])+L"」个人读音记忆？\n\n将重置该词条、简拼映射、此读音的拼音切分偏好及此词作为后续词的搭配。基础词库、其他完整读音保留；以后再次确认仍可重新学习。";
            if(MessageBoxW(window,question.c_str(),L"忘记读音记忆",MB_OKCANCEL|MB_ICONQUESTION)!=IDOK)return 0;
            const auto directory=std::filesystem::u8path(state->path).parent_path().u8string();
            const auto result=imesettings::ForgetReadingMemory(directory,entry.fields,entry.revision);
            if(!result.complete) {
                std::wstring text=result.changed.empty()
                    ? L"没有更改记忆。所选词可能已被其他程序更新，或文件暂时不可读，请刷新后重试。"
                    : L"仅完成了部分渠道的重置。词条仍保留，刷新后可再次选择并重试。\n\n未完成：";
                if(!result.changed.empty())for(const auto& name:result.failed)text+=L"\n"+py::memory::Wide(name);
                MessageBoxW(window,text.c_str(),L"读音记忆未全部重置",MB_OK|MB_ICONINFORMATION);
            }
            Reload(*state);return 0;
        }
        break;
    }
    case WM_CLOSE:DestroyWindow(window);return 0;
    case WM_NCDESTROY: {
        mnbrand::ReleaseWindowIcons(window);
        const bool quit=state->standalone;SetWindowLongPtrW(window,GWLP_USERDATA,0);delete state;
        if(quit)PostQuitMessage(0);return DefWindowProcW(window,message,wp,lp);
    }
    }
    return DefWindowProcW(window,message,wp,lp);
}
inline bool HandleMessage(MSG& message) {
    const HWND window=GetAncestor(message.hwnd,GA_ROOT);
    wchar_t name[64]{};
    return window&&GetClassNameW(window,name,64)&&wcscmp(name,L"MnemosynePersonalMemory")==0
        &&IsDialogMessageW(window,&message);
}
inline HWND Open(HWND owner,const std::wstring& directory,bool standalone=false,bool visible=true) {
    if(directory.empty())return nullptr;
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_LISTVIEW_CLASSES|ICC_STANDARD_CLASSES};InitCommonControlsEx(&controls);
    WNDCLASSW klass{};klass.lpfnWndProc=WindowProc;klass.hInstance=GetModuleHandleW(nullptr);
    klass.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));klass.lpszClassName=L"MnemosynePersonalMemory";
    if(!RegisterClassW(&klass)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return nullptr;
    std::unique_ptr<State> state(new(std::nothrow) State);if(!state)return nullptr;
    state->path=Utf8(directory+L"\\tip_windows_words.tsv");state->standalone=standalone;
    RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    const int dpi=owner?(int)GetDpiForWindow(owner):(int)GetDpiForSystem();
    const int width=(std::min)(MulDiv(760,dpi,96),(int)(work.right-work.left-24));
    const int height=(std::min)(MulDiv(540,dpi,96),(int)(work.bottom-work.top-24));
    HWND window=CreateWindowExW(WS_EX_APPWINDOW,klass.lpszClassName,L"个人词条记忆",WS_OVERLAPPEDWINDOW,
        work.left+(work.right-work.left-width)/2,work.top+(work.bottom-work.top-height)/2,width,height,
        owner,nullptr,klass.hInstance,&state);
    // WM_NCCREATE transfers ownership; earlier creation failures retain RAII cleanup.
    if(window&&visible){ShowWindow(window,SW_SHOWNORMAL);SetFocus(GetDlgItem(window,Search));}return window;
}
}
