// Native controls and explicit operations, using isolated synthetic memory only.
#define UNICODE
#define _UNICODE
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <gdiplus.h>
#include <filesystem>
#include <cassert>
#include <iostream>
#include "../LocalMemoryStore.h"
#pragma comment(linker,"\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
static int dialogs=0,notifications=0;static bool acceptDialog=true;static std::wstring lastDialogText;
static int WINAPI FixtureDialog(HWND,LPCWSTR text,LPCWSTR,UINT flags){++dialogs;lastDialogText=text;return (flags&MB_OKCANCEL)?(acceptDialog?IDOK:IDCANCEL):IDOK;}
static BOOL WINAPI FixturePost(HWND,UINT,WPARAM,LPARAM){++notifications;return TRUE;}
#define MessageBoxW FixtureDialog
#define PostMessageW FixturePost
#include "../memory-manager.h"
#undef MessageBoxW
#undef PostMessageW
static void Capture(HWND window,const std::filesystem::path& path){
 RECT r{};GetWindowRect(window,&r);r.right-=r.left;r.bottom-=r.top;HDC screen=GetDC(nullptr),dc=CreateCompatibleDC(screen);HBITMAP image=CreateCompatibleBitmap(screen,r.right,r.bottom);auto before=SelectObject(dc,image);
 SendMessageW(window,WM_PRINT,(WPARAM)dc,PRF_NONCLIENT|PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);
 CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
 {Gdiplus::Bitmap bitmap(image,nullptr);assert(bitmap.Save(path.c_str(),&png,nullptr)==0);}
 SelectObject(dc,before);DeleteObject(image);DeleteDC(dc);ReleaseDC(nullptr,screen);
}
int wmain(){
 const auto directory=std::filesystem::current_path()/L"artifacts"/L"memory-manager-tests"/py::memory::Wide(py::memory::UniqueId());std::filesystem::create_directories(directory);
 const auto path=(directory/L"tip_user_words.tsv").u8string();py::memory::Store stored;assert(stored.Load(path));
 for(int i=0;i<135;++i)stored.Record({"ce shi "+std::to_string(i),"测试词"+std::to_string(i)});
 stored.Record({"ni hao","你好"});stored.Record({"ni hao","拟好"},false);stored.Record({"zhong guo","中国"});assert(stored.Save(path));
 const auto initialParsePath=(directory/L"tip_learn.tsv").u8string(),initialBigramPath=(directory/L"tip_user_bigrams.tsv").u8string();
 py::memory::Store initialParse,initialBigram(3);assert(initialParse.Load(initialParsePath)&&initialBigram.Load(initialBigramPath));
 initialParse.Record({"nihao","ni hao"});initialBigram.Record({"wo","ni hao","你好"});assert(initialParse.Save(initialParsePath)&&initialBigram.Save(initialBigramPath));
 initialParse.Record({"nhao","ni hao"});initialBigram.Record({"unflushed-left","ni hao","你好"});
 ULONG_PTR gdip;Gdiplus::GdiplusStartupInput startup;assert(Gdiplus::GdiplusStartup(&gdip,&startup,nullptr)==0);
 HWND window=imemanager::Open(nullptr,directory.wstring(),false,false);assert(window&&!IsWindowVisible(window));
 auto* state=(imemanager::State*)GetWindowLongPtrW(window,GWLP_USERDATA);assert(state&&state->total==138&&ListView_GetItemCount(state->list)==100);
 SendMessageW(window,WM_COMMAND,imemanager::Next,0);assert(state->offset==100&&state->entries.size()==38);
 SendMessageW(window,WM_COMMAND,imemanager::Previous,0);assert(state->offset==0&&state->entries.size()==100);
 SetWindowTextW(state->search,L"NIHAO");SendMessageW(window,WM_TIMER,imemanager::Search,0);assert(state->total==2&&state->entries.size()==2);
 ListView_SetItemState(state->list,0,LVIS_SELECTED,LVIS_SELECTED);acceptDialog=false;SendMessageW(window,WM_COMMAND,imemanager::Forget,0);assert(state->total==2&&!notifications);
 acceptDialog=true;SendMessageW(window,WM_COMMAND,imemanager::Forget,0);assert(state->total==1&&notifications==1);
 assert(initialParse.Save(initialParsePath)&&initialBigram.Save(initialBigramPath));
 assert(initialParse.Rows().empty()&&initialBigram.Rows().empty());
 ListView_SetItemState(state->list,0,LVIS_SELECTED,LVIS_SELECTED);const auto stale=state->entries[0];py::memory::Store peer;assert(peer.Load(path));peer.Record(stale.fields);assert(peer.Save(path));
 SendMessageW(window,WM_COMMAND,imemanager::Forget,0);assert(state->total==1&&notifications==1);
 SetWindowTextW(state->search,L"不存在的词");SendMessageW(window,WM_TIMER,imemanager::Search,0);assert(state->total==0&&state->entries.empty()&&!IsWindowEnabled(state->forget));
 SetWindowTextW(state->search,L"");SendMessageW(window,WM_TIMER,imemanager::Search,0);assert(state->total==137);
 Capture(window,directory/L"manager-100.png");
 RECT suggested{0,0,1140,810};SendMessageW(window,WM_DPICHANGED,MAKELONG(144,144),(LPARAM)&suggested);Capture(window,directory/L"manager-150.png");
 RECT client;GetClientRect(window,&client);for(HWND child=GetWindow(window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){RECT rect;GetWindowRect(child,&rect);MapWindowPoints(nullptr,window,(POINT*)&rect,2);assert(rect.left>=0&&rect.top>=0&&rect.right<=client.right&&rect.bottom<=client.bottom);}
 DestroyWindow(window);Gdiplus::GdiplusShutdown(gdip);
 // Removing the final item of the final page returns to a valid page.
 const auto lastPage=directory/L"last-page";std::filesystem::create_directories(lastPage);
 py::memory::Store last;assert(last.Load((lastPage/L"tip_user_words.tsv").u8string()));
 for(int i=0;i<101;++i)last.Record({"ce shi "+std::to_string(i),"词"+std::to_string(i)});
 assert(last.Save((lastPage/L"tip_user_words.tsv").u8string()));
 window=imemanager::Open(nullptr,lastPage.wstring(),false,false);assert(window);
 state=(imemanager::State*)GetWindowLongPtrW(window,GWLP_USERDATA);
 SendMessageW(window,WM_COMMAND,imemanager::Next,0);assert(state->offset==100&&state->entries.size()==1);
 ListView_SetItemState(state->list,0,LVIS_SELECTED,LVIS_SELECTED);SendMessageW(window,WM_COMMAND,imemanager::Forget,0);
 assert(state->total==100&&state->offset==0&&state->entries.size()==100);DestroyWindow(window);
 // A failed backup must not clear even the first table.
 const auto blocked=directory/L"blocked-backup";std::filesystem::create_directories(blocked);
 py::memory::Store blockedStore;assert(blockedStore.Load((blocked/L"tip_learn.tsv").u8string()));
 blockedStore.Record({"ceshi","ce shi"});assert(blockedStore.Save((blocked/L"tip_learn.tsv").u8string()));
 {std::ofstream barrier(blocked/L"memory-backups");barrier<<"not a directory";}
 std::string blockedBackup;assert(!imesettings::BackupAndClearLocalMemory(blocked.u8string(),&blockedBackup));
 py::memory::Store intact;assert(intact.Load((blocked/L"tip_learn.tsv").u8string())&&intact.Rows().size()==1);
 // Explicit clear backs up each channel before changing generation.
 py::memory::Store parse(2),bigrams(3);const auto parsePath=(directory/L"tip_learn.tsv").u8string(),bigramPath=(directory/L"tip_user_bigrams.tsv").u8string();assert(parse.Load(parsePath)&&bigrams.Load(bigramPath));parse.Record({"ceshi","ce shi"});bigrams.Record({"wo","ni hao","你好"});assert(parse.Save(parsePath)&&bigrams.Save(bigramPath));
 std::string backup;std::vector<std::string> failed;assert(imesettings::BackupAndClearLocalMemory(directory.u8string(),&backup,&failed)&&failed.empty());
 py::memory::Store after;assert(after.Load(path)&&after.Rows().empty());py::memory::Store before;assert(before.Load(backup+"/tip_user_words.tsv")&&before.Rows().size()==137);
 assert(std::filesystem::exists(py::memory::Wide(backup+"/tip_learn.tsv"))&&std::filesystem::exists(py::memory::Wide(backup+"/tip_user_bigrams.tsv")));
 // A partial related-file failure keeps the visible word so the operation can
 // be retried, and the dialog accurately identifies the failed channel.
 const auto partialDir=directory/L"partial-forget";std::filesystem::create_directories(partialDir);
 const auto partialWords=(partialDir/L"tip_user_words.tsv").u8string(),partialBigrams=(partialDir/L"tip_user_bigrams.tsv").u8string();
 py::memory::Store partialWord,partialBigram(3);assert(partialWord.Load(partialWords)&&partialBigram.Load(partialBigrams));
 partialWord.Record({"ni hao","你好"});partialBigram.Record({"wo","ni hao","你好"});assert(partialWord.Save(partialWords)&&partialBigram.Save(partialBigrams));
 window=imemanager::Open(nullptr,partialDir.wstring(),false,false);assert(window);state=(imemanager::State*)GetWindowLongPtrW(window,GWLP_USERDATA);
 ListView_SetItemState(state->list,0,LVIS_SELECTED,LVIS_SELECTED);
 HANDLE partialBlock=CreateFileW(py::memory::Wide(partialBigrams).c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);assert(partialBlock!=INVALID_HANDLE_VALUE);
 SendMessageW(window,WM_COMMAND,imemanager::Forget,0);CloseHandle(partialBlock);
 assert(state->total==1&&lastDialogText.find(L"部分渠道")!=std::wstring::npos&&lastDialogText.find(L"tip_user_bigrams.tsv")!=std::wstring::npos);
 ListView_SetItemState(state->list,0,LVIS_SELECTED,LVIS_SELECTED);SendMessageW(window,WM_COMMAND,imemanager::Forget,0);assert(state->total==0);DestroyWindow(window);
 std::cout<<"PASS native memory manager: search/page/cancel/forget/stale confirmation/empty/DPI/backup-clear; synthetic "<<directory.u8string()<<'\n';
}
