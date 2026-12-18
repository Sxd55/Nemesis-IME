#include "../settings-updates.h"
#include "../build-version.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <sstream>
using namespace mnemosyne::updates;
static unsigned cases=0;
static void Expect(bool okay,const char* label){++cases;if(!okay){printf("FAIL %u %s\n",cases,label);exit(1);}}
static std::string ResponseBody(){return "{\"tag_name\":\"v2027.10.21\",\"name\":\"Nemesis v2027.10.21\",\"body\":\"- 新增功能测试\",\"draft\":false,\"prerelease\":false,\"html_url\":\"https://github.com/example/Mnemosyne/releases/tag/v2027.10.21\",\"assets\":[{\"name\":\"Nemesis-Setup.exe\",\"size\":20480,\"browser_download_url\":\"https://github.com/example/Mnemosyne/releases/download/v2027.10.21/Nemesis-Setup.exe\"}]}";}
static void Write(const std::wstring& path,const std::string& bytes){std::ofstream file(path,std::ios::binary);file<<bytes;file.close();Expect(!!file,"synthetic fixture written");}
static std::string Read(const std::wstring& path){std::string out;DWORD error;Expect(imesettings::update_detail::ReadBytes(path,out,error),"synthetic fixture read");return out;}
static void Finish(imesettings::UpdateController& controller){const auto end=GetTickCount64()+3000;while(controller.Poll()&&GetTickCount64()<end)Sleep(1);Expect(!controller.GetSnapshot().busy,"worker finished");controller.Poll();}
int main(){
 const std::wstring directory=imesettings::update_detail::AbsolutePath(L"artifacts\\settings-updates");CreateDirectoryW(directory.c_str(),nullptr);const auto path=directory+L"\\fixture.ini";
 const std::string old="# old settings\nstyle=25\nfont_size=14\nsmart_punct=1\nunknown_keep=value\n[other]\nrepository=keep-this\n";Write(path,old);
 std::atomic<unsigned> requests{0};Transport fast=[&](const Repository&){++requests;return Response{200,0,ResponseBody()};};
 imesettings::UpdateController controller(fast);controller.Initialize(path,MNEMOSYNE_VERSION);auto snapshot=controller.GetSnapshot();Expect(!snapshot.automatic&&!snapshot.busy&&!snapshot.hasRelease&&snapshot.repository.empty(),"legacy defaults offline and auto off");
 Expect(!controller.CheckNow()&&!controller.MaybeCheckAutomatic()&&requests==0,"unconfigured manual and auto never call transport");
 Expect(!controller.SetRepository(L"https://github.com.evil.test/user/repo")&&Read(path)==old,"invalid URL leaves old config untouched");
 Expect(!controller.SetRepository(L"https://github.com/所有者/仓库")&&Read(path)==old,"non ASCII URL rejected without corruption");
 Expect(controller.SetRepository(L"  https://github.com/example/Mnemosyne.git  "),"repository persists canonical URL");
 auto persisted=Read(path);Expect(persisted.find("style=25\nfont_size=14\nsmart_punct=1")!=std::string::npos&&persisted.find("unknown_keep=value")!=std::string::npos&&persisted.find("[other]\nrepository=keep-this")!=std::string::npos,"all unrelated legacy and section fields preserved");
 Expect(persisted.find("[updates]\nautomatic=0\nrepository=https://github.com/example/Mnemosyne")!=std::string::npos,"new updates section present");
 Expect(!controller.MaybeCheckAutomatic()&&requests==0,"configured repository does not enable auto implicitly");
 Expect(controller.CheckNow(),"manual starts asynchronous worker");Finish(controller);snapshot=controller.GetSnapshot();Expect(requests==1&&snapshot.hasRelease&&snapshot.canOneClick&&snapshot.version=="v2027.10.21"&&!snapshot.busy,"newer release asynchronously reported");
 Expect(controller.SetAutomatic(true),"auto opt in persisted");Expect(!controller.MaybeCheckAutomatic()&&requests==1,"recent manual attempt prevents duplicate automatic check");
 imesettings::UpdateController reload(fast);reload.Initialize(path,MNEMOSYNE_VERSION);Expect(reload.GetSnapshot().automatic&&!reload.MaybeCheckAutomatic()&&requests==1,"close and reopen preserves daily cooldown");
 std::ostringstream whole;whole<<"style=17\nfont_size=16\n";controller.WriteFields(whole);Write(path,whole.str());imesettings::UpdateController afterFullSave(fast);afterFullSave.Initialize(path,MNEMOSYNE_VERSION);Expect(afterFullSave.GetSnapshot().automatic&&afterFullSave.GetSnapshot().repository==L"https://github.com/example/Mnemosyne"&&!afterFullSave.MaybeCheckAutomatic(),"normal full settings save retains update values");
 // An automatic check that is actually due must reach the transport.
 Write(path,"style=25\n[updates]\nautomatic=1\nrepository=https://github.com/example/Mnemosyne\nlast_attempt_unix=0\n");imesettings::UpdateController due(fast);due.Initialize(path,MNEMOSYNE_VERSION);Expect(due.MaybeCheckAutomatic(),"due automatic request starts");Finish(due);Expect(requests==2&&due.GetSnapshot().hasRelease,"due auto reached worker transport rather than self throttling");
 // Slow worker is held by a test event. No actual network or HWND is used.
 HANDLE started=CreateEventW(nullptr,TRUE,FALSE,nullptr),release=CreateEventW(nullptr,TRUE,FALSE,nullptr),finished=CreateEventW(nullptr,TRUE,FALSE,nullptr);
 Transport blocked=[&](const Repository&){++requests;SetEvent(started);WaitForSingleObject(release,3000);SetEvent(finished);return Response{200,0,ResponseBody()};};
 imesettings::UpdateController changing(blocked);changing.Initialize(path,MNEMOSYNE_VERSION);auto start=std::chrono::steady_clock::now();Expect(changing.CheckNow(),"slow check starts");Expect(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<200,"check launch does not wait for blocked network");Expect(WaitForSingleObject(started,1000)==WAIT_OBJECT_0,"background request entered");Expect(changing.GetSnapshot().busy&&!changing.CheckNow(),"repeated check cannot create overlapping workers");
 Expect(changing.SetRepository(L"https://github.com/example/Other"),"repository can change while request pending");SetEvent(release);Finish(changing);Expect(!changing.GetSnapshot().hasRelease&&changing.GetSnapshot().repository==L"https://github.com/example/Other","stale earlier repository result discarded");
 ResetEvent(started);ResetEvent(release);ResetEvent(finished);{
   auto closing=std::make_unique<imesettings::UpdateController>(blocked);closing->Initialize(path,MNEMOSYNE_VERSION);Expect(closing->CheckNow()&&WaitForSingleObject(started,1000)==WAIT_OBJECT_0,"close fixture worker entered");start=std::chrono::steady_clock::now();closing->Shutdown();closing.reset();Expect(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<100,"closing controller never joins network on UI thread");
 }SetEvent(release);Expect(WaitForSingleObject(finished,1000)==WAIT_OBJECT_0,"closed owner worker finishes without callback or freed controller access");Sleep(10);CloseHandle(started);CloseHandle(release);CloseHandle(finished);
 imesettings::UpdateController badVersion(fast);badVersion.Initialize(path,"");auto before=requests.load();Expect(!badVersion.CheckNow()&&requests==before,"missing release version remains offline");
 const auto missing=directory+L"\\missing\\fixture.ini";imesettings::UpdateController failure(fast);failure.Initialize(missing,MNEMOSYNE_VERSION);Expect(!failure.SetRepository(L"https://github.com/example/Mnemosyne")&&failure.GetSnapshot().repository.empty(),"save failure does not pretend configuration changed");
 Expect(due.SetRepository(L"")&&due.GetSnapshot().repository.empty()&&!due.CheckNow(),"clearing repository pauses future checks");
 // Test built-in default repo + default automatic + one-click download/progress/cancel/skip lifecycle
 const auto freshPath=directory+L"\\fresh-default.ini";DeleteFileW(freshPath.c_str());
 DownloadTransport mockDownload=[&](const std::string&,const std::string&,const std::string&,uint64_t expectedSize,const std::wstring& dest,const std::atomic<bool>* cancel,const DownloadProgressFn& onProg){
  DownloadOutcome out;out.localPath=dest;
  if(onProg)onProg(expectedSize/2,expectedSize,4096000);
  if(cancel&&cancel->load()){out.cancelled=true;return out;}
  if(onProg)onProg(expectedSize,expectedSize,4096000);
  out.ok=true;out.bytesWritten=expectedSize;return out;
 };
 imesettings::UpdateController oneClick(fast,mockDownload);
 oneClick.Initialize(freshPath,MNEMOSYNE_FILE_VERSION_STRING,"https://github.com/example/Mnemosyne",true);
 auto ds=oneClick.GetSnapshot();
 Expect(ds.automatic&&ds.repository==L"https://github.com/example/Mnemosyne","fresh install defaults to official repo and automatic=true");
 Expect(oneClick.CheckNow(),"oneClick check starts");Finish(oneClick);
 Expect(oneClick.GetSnapshot().canOneClick,"oneClick available when asset present");
 Expect(oneClick.StartOneClickUpdate(directory+L"\\mock-setup.exe"),"one-click download starts");
 Finish(oneClick);
 auto doneSnap=oneClick.GetSnapshot();
 Expect(doneSnap.readyToLaunch&&doneSnap.downloadPercent==100,"download transitions to readyToLaunch");
 std::wstring readyPath;
 Expect(oneClick.TakeReadyInstaller(readyPath)&&readyPath==directory+L"\\mock-setup.exe","TakeReadyInstaller returns path once");
 Expect(!oneClick.TakeReadyInstaller(readyPath),"TakeReadyInstaller cannot fire twice");
 oneClick.NotifyLaunchCancelled();
 Expect(oneClick.GetSnapshot().stage==imesettings::UpdateStage::Available,"UAC cancel cleanly restores Available");
 Expect(oneClick.SkipAvailableVersion(),"skip version saves");
 imesettings::UpdateController reloadSkip(fast,mockDownload);
 reloadSkip.Initialize(freshPath,MNEMOSYNE_FILE_VERSION_STRING,"https://github.com/example/Mnemosyne",true);
 Expect(reloadSkip.GetSnapshot().skippedVersion=="v2027.10.21","skipped version persists across restart");
 printf("PASS %u settings update checks; synthetic INI only, no HTTP or browser opened\n",cases);return 0;
}
