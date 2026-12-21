#include "../update-service.h"
#include <cstdio>
#include <cstdlib>
using namespace mnemosyne::updates;
static unsigned count=0;
static void Expect(bool value,const char* label){++count;if(!value){printf("FAIL %u %s\n",count,label);exit(1);}}
static std::string Release(const char* tag="v1.2.0",const char* extra=""){
 return std::string("{\"tag_name\":\"")+tag+"\",\"draft\":false,\"prerelease\":false,\"html_url\":\"https://github.com/example/Mnemosyne/releases/tag/"+tag+"\",\"assets\":[]"+extra+"}";
}
int main(){
 Repository repository;for(const char* url:{"https://github.com/example/Mnemosyne","https://github.com/example/Mnemosyne/","https://github.com/example/Mnemosyne.git"})Expect(ParseRepository(url,repository)&&repository.Url()=="https://github.com/example/Mnemosyne","valid repository canonicalizes");
 for(const char* url:{"","http://github.com/example/repo","https://github.com.evil.test/example/repo","https://evil@github.com/example/repo","https://github.com/example/repo?x=1","https://github.com/example/repo#x","https://github.com/example/repo/releases","https://github.com/example/../repo","https://github.com/example/%2e%2e","https://github.com/example/a b","https://github.com/-example/repo","https://github.com/ex--ample/repo","https://github.com/example/.hidden","https://github.com/example/repo.","https://github.com/example/repo\\other"})Expect(!ParseRepository(url,repository),"unsafe repository rejected");
 Version a,b;Expect(ParseVersion("v1.2.3",a)&&a.major==1&&a.minor==2&&a.patch==3,"version parses");
 for(const char* bad:{"","v","1.2","1.2.3.4.5","01.2.3","1.02.3","1.2.03","-1.2.3","1.2.3-","1.2.3-01","1.2.3-rc..1","1.2.3+","1.2.3+test..build","4294967296.0.0","1.2.3/path"})Expect(!ParseVersion(bad,a),"malformed version rejected");
 Expect(ParseVersion("v2026.12.18.3",a)&&a.major==2026&&a.minor==12&&a.patch==18&&a.revision==3,"4-part version parses");
 Expect(ParseVersion("2026.12.18",a)&&ParseVersion("2026.12.18.0",b)&&Compare(a,b)==0,"3-part equals 4-part .0");
 Expect(ParseVersion("2026.12.18.2",a)&&ParseVersion("2026.12.18.3",b)&&Compare(a,b)<0,"4-part revision ordering");
 Expect(ParseVersion("2026.12.18.9",a)&&ParseVersion("2026.12.18.10",b)&&Compare(a,b)<0,"4-part numeric revision ordering");
 const char* ordered[]={"1.0.0-alpha","1.0.0-alpha.1","1.0.0-alpha.beta","1.0.0-beta","1.0.0-beta.2","1.0.0-beta.11","1.0.0-rc.1","1.0.0","1.0.1","1.2.0","2.0.0"};
 for(size_t i=1;i<sizeof(ordered)/sizeof(*ordered);++i){Expect(ParseVersion(ordered[i-1],a)&&ParseVersion(ordered[i],b)&&Compare(a,b)<0&&Compare(b,a)>0,"semver ordering");}
 Expect(ParseVersion("1.2.3+first",a)&&ParseVersion("1.2.3+second",b)&&Compare(a,b)==0,"build metadata ignored");
 unsigned requests=0;Transport fixture=[&](const Repository& repo){++requests;Expect(repo.owner=="example"&&repo.name=="Mnemosyne","transport only receives verified owner/repo");return Response{200,0,Release()};};
 Options options;Expect(Check(options,"1.0.0",true,1000,fixture).status==Status::NotConfigured&&requests==0,"unconfigured is offline");
 options.repository="https://bad.test/repo";Expect(Check(options,"1.0.0",true,1000,fixture).status==Status::InvalidRepository&&requests==0,"invalid repository is offline");
 options.repository="https://github.com/example/Mnemosyne";Expect(Check(options,"1.0.0",false,1000,fixture).status==Status::Disabled&&requests==0,"automatic defaults off");
 Expect(Check(options,"",true,1000,fixture).status==Status::InvalidVersion&&requests==0,"unconfigured version not compared");
 auto result=Check(options,"1.0.0",true,1000,fixture);Expect(result.status==Status::UpdateAvailable&&result.attempted&&requests==1&&result.version=="v1.2.0"&&result.downloadUrl.empty(),"newer release without setup is still an update");
 options.automatic=true;options.lastAttemptUnix=1000;Expect(Check(options,"1.0.0",false,1001,fixture).status==Status::NotDue&&requests==1,"automatic rate limited to daily");
 Expect(Check(options,"1.0.0",false,999,fixture).status==Status::NotDue&&requests==1,"clock reversal cannot cause request loop");
 Expect(Check(options,"1.0.0",false,87400,fixture).status==Status::UpdateAvailable&&requests==2,"automatic is due after one day");
 Expect(Check(options,"1.2.0",true,1001,fixture).status==Status::Current,"equal version current");
 Expect(Check(options,"2.0.0",true,1001,fixture).status==Status::Current,"older server does not downgrade");
 Expect(ParseRepository(options.repository,repository)&&ParseVersion("1.0.0",a),"fixtures initialize");
 for(DWORD status:{404u,403u,429u,500u,302u}){auto response=Interpret(repository,a,Response{status,0,""});Expect(response.status==(status==404?Status::SourceUnavailable:status==403||status==429?Status::RateLimited:Status::NetworkError),"HTTP failures never claim current");}
 Expect(Interpret(repository,a,Response{0,ERROR_TIMEOUT,""}).status==Status::NetworkError,"network failure");
 for(const auto& body:{"{}", "[]", "{\"draft\":false,\"draft\":true}", "{\"value\":\"\\uD800\"}", "{\"value\":01}", "{\"value\":1e}", "{\"value\":true,}", "{\"value\":\"\\x00\"}"})Expect(Interpret(repository,a,Response{200,0,body}).status==Status::InvalidResponse,"strict JSON rejects malformed content");
 Expect(Interpret(repository,a,Response{200,0,std::string(MaxResponseBytes+1,'x')}).status==Status::InvalidResponse,"response cap");
 auto draft=Release();draft.replace(draft.find("\"draft\":false"),13,"\"draft\":true");Expect(Interpret(repository,a,Response{200,0,draft}).status==Status::NoStableRelease,"draft rejected");
 auto prerelease=Release("v2.0.0-beta.1");Expect(Interpret(repository,a,Response{200,0,prerelease}).status==Status::NoStableRelease,"prerelease tag rejected even when flag false");
 auto unsafe=Release();unsafe.replace(unsafe.find("https://github.com/"),19,"https://evil.test/");Expect(Interpret(repository,a,Response{200,0,unsafe}).status==Status::UnsafeRelease,"foreign release page rejected");
 auto duplicate=Release("v1.2.0",",\"tag_name\":\"v9.0.0\"");Expect(Interpret(repository,a,Response{200,0,duplicate}).status==Status::InvalidResponse,"duplicate security field rejected");
 const std::string hash(64,'a');const std::string goodAsset="[{\"name\":\"Mnemosyne-Setup.exe\",\"browser_download_url\":\"https://github.com/example/Mnemosyne/releases/download/v1.2.0/Mnemosyne-Setup.exe\",\"digest\":\"sha256:"+hash+"\"}]";
 auto withAsset=Release();withAsset.replace(withAsset.find("[]"),2,goodAsset);result=Interpret(repository,a,Response{200,0,withAsset});Expect(result.status==Status::UpdateAvailable&&result.sha256==hash&&!result.downloadUrl.empty(),"verified same-repository setup metadata");
 auto badAsset=withAsset;badAsset.replace(badAsset.find("/releases/download/"),19,"/releases/elsewhere/");Expect(Interpret(repository,a,Response{200,0,badAsset}).status==Status::UnsafeRelease,"off-path asset rejected");
 auto badHash=withAsset;badHash.replace(badHash.find("sha256:"),7,"sha1:");Expect(Interpret(repository,a,Response{200,0,badHash}).status==Status::UnsafeRelease,"invalid digest rejected");
 Transport throwing=[](const Repository&)->Response{throw 1;};Expect(Check(options,"1.0.0",true,1000,throwing).status==Status::NetworkError,"transport exception contained");
 auto caseRepo=repository;caseRepo.owner="EXAMPLE";caseRepo.name="mnemosyne";Expect(Interpret(caseRepo,a,Response{200,0,Release()}).status==Status::UpdateAvailable,"repository owner/name case does not reject same source");
 detail::Json parsed;Expect(detail::Parser("{\"text\":\"\\uD834\\uDD1E\"}").Parse(parsed),"valid surrogate pair supported");
 Expect(!detail::Parser(std::string("{\"text\":\"")+char(-1)+"\"}").Parse(parsed),"invalid UTF8 rejected");
 uint32_t random=0x12345678;for(int i=0;i<5000;++i){std::string fuzz;for(int j=0;j<(i%200);++j){random=random*1664525u+1013904223u;fuzz+=(char)(random>>24);}detail::Json value;detail::Parser(fuzz).Parse(value);}Expect(true,"5000 bounded parser fuzz inputs returned safely");
 Expect(std::wstring(Message(Status::NetworkError)).find(L"最新版")!=std::wstring::npos,"network error explains unknown current status");
 // Verify Nemesis-Setup.exe preferred over legacy setup, plus Nemesis-Setup.json manifestUrl, size and notes
 const std::string nemesisRelease="{\"tag_name\":\"v2026.12.19.1\",\"name\":\"Nemesis v2026.12.19.1\",\"body\":\"## 更新日志\\n- 新增一键更新\\n- 修复细节\",\"draft\":false,\"prerelease\":false,\"html_url\":\"https://github.com/example/Mnemosyne/releases/tag/v2026.12.19.1\",\"assets\":[{\"name\":\"MMfreeIME-Setup.exe\",\"size\":12345,\"browser_download_url\":\"https://github.com/example/Mnemosyne/releases/download/v2026.12.19.1/MMfreeIME-Setup.exe\"},{\"name\":\"Nemesis-Setup.exe\",\"size\":20848552,\"browser_download_url\":\"https://github.com/example/Mnemosyne/releases/download/v2026.12.19.1/Nemesis-Setup.exe\",\"digest\":\"sha256:"+hash+"\"},{\"name\":\"Nemesis-Setup.json\",\"size\":512,\"browser_download_url\":\"https://github.com/example/Mnemosyne/releases/download/v2026.12.19.1/Nemesis-Setup.json\"}]}";
 Version curVer;Expect(ParseVersion("2026.12.18.3",curVer),"current 4-part version parses");
 auto nr=Interpret(repository,curVer,Response{200,0,nemesisRelease});
 Expect(nr.status==Status::UpdateAvailable&&nr.downloadUrl.find("Nemesis-Setup.exe")!=std::string::npos&&nr.manifestUrl.find("Nemesis-Setup.json")!=std::string::npos&&nr.assetSize==20848552&&nr.sha256==hash&&nr.releaseNotes.find("新增一键更新")!=std::string::npos,"Nemesis-Setup.exe + manifest + notes parsed");
 // Verify Mnemosyne-Setup.exe / Mnemosyne-Setup.json take highest priority over legacy Nemesis-Setup bridge
 const std::string mnRelease="{\"tag_name\":\"v2026.12.21.1\",\"name\":\"Mnemosyne v2026.12.21.1\",\"body\":\"- 回归 Mnemosyne 品牌与双泉标志\",\"draft\":false,\"prerelease\":false,\"html_url\":\"https://github.com/example/Mnemosyne/releases/tag/v2026.12.21.1\",\"assets\":[{\"name\":\"Nemesis-Setup.exe\",\"size\":20848552,\"browser_download_url\":\"https://github.com/example/Mnemosyne/releases/download/v2026.12.21.1/Nemesis-Setup.exe\",\"digest\":\"sha256:"+hash+"\"},{\"name\":\"Nemesis-Setup.json\",\"size\":512,\"browser_download_url\":\"https://github.com/example/Mnemosyne/releases/download/v2026.12.21.1/Nemesis-Setup.json\"},{\"name\":\"Mnemosyne-Setup.exe\",\"size\":21100000,\"browser_download_url\":\"https://github.com/example/Mnemosyne/releases/download/v2026.12.21.1/Mnemosyne-Setup.exe\",\"digest\":\"sha256:"+hash+"\"},{\"name\":\"Mnemosyne-Setup.json\",\"size\":600,\"browser_download_url\":\"https://github.com/example/Mnemosyne/releases/download/v2026.12.21.1/Mnemosyne-Setup.json\"}]}";
 auto mr=Interpret(repository,curVer,Response{200,0,mnRelease});
 Expect(mr.status==Status::UpdateAvailable&&mr.downloadUrl.find("Mnemosyne-Setup.exe")!=std::string::npos&&mr.manifestUrl.find("Mnemosyne-Setup.json")!=std::string::npos&&mr.assetSize==21100000&&mr.releaseNotes.find("双泉标志")!=std::string::npos,"Mnemosyne-Setup.exe + manifest preferred over bridge");
 // Verify HTTPS URL parser & trusted download host allowlist
 ParsedUrl pu;
 Expect(ParseHttpsUrl("https://objects.githubusercontent.com/github-production-release-asset/123?sig=abc",pu)&&pu.host=="objects.githubusercontent.com"&&IsTrustedDownloadHost(pu.host),"trusted githubusercontent redirect allowed");
 Expect(ParseHttpsUrl("https://release-assets.githubusercontent.com/file.exe",pu)&&IsTrustedDownloadHost(pu.host),"trusted release-assets host allowed");
 Expect(ParseHttpsUrl("https://github.com/Sxd55/Nemesis-IME/releases/download/v1/Nemesis-Setup.exe",pu)&&IsTrustedDownloadHost(pu.host),"trusted github.com host allowed");
 for(const char* evil:{"http://github.com/a","https://github.com.evil.test/a","https://evilgithubusercontent.com/a","https://user@github.com/a","https://evil.example.com/file.exe"}){
  bool ok=ParseHttpsUrl(evil,pu)&&IsTrustedDownloadHost(pu.host);
  Expect(!ok,"untrusted or downgraded download URL rejected");
 }
 // Verify MMFREE03 structural verification on synthetic valid & tampered files
 CreateDirectoryW(L"artifacts\\update-service",nullptr);
 const std::wstring validPkg=L"artifacts\\update-service\\valid-pkg.exe";
 {
  HANDLE f=CreateFileW(validPkg.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
  Expect(f!=INVALID_HANDLE_VALUE,"create synthetic package");
  std::vector<char> stub(512,'X');stub[0]='M';stub[1]='Z';
  DWORD wr=0;WriteFile(f,stub.data(),(DWORD)stub.size(),&wr,nullptr);
  char payload[100]{};WriteFile(f,payload,sizeof(payload),&wr,nullptr);
  char footer[88]{};memcpy(footer,"MMFREE03",8);
  for(int i=0;i<10;++i){uint64_t l=10;memcpy(footer+8+i*8,&l,8);}
  WriteFile(f,footer,sizeof(footer),&wr,nullptr);
  CloseHandle(f);
 }
 std::wstring reason;
 Expect(VerifyNemesisInstallerStructure(validPkg,reason),"valid MZ+MMFREE03 installer passes structure check");
 const std::wstring badPkg=L"artifacts\\update-service\\bad-pkg.exe";
 {
  HANDLE f=CreateFileW(badPkg.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
  std::vector<char> junk(512,'A');DWORD wr=0;WriteFile(f,junk.data(),(DWORD)junk.size(),&wr,nullptr);CloseHandle(f);
 }
 Expect(!VerifyNemesisInstallerStructure(badPkg,reason),"corrupted non-PE installer rejected");
 DeleteFileW(validPkg.c_str());DeleteFileW(badPkg.c_str());
 // Verify zero-rate-limit web redirect & manifest fallback synthesis
 {
  Repository r{"Sxd55","Nemesis-IME"};
  std::string tag;bool noRel=false;
  Expect(detail::ExtractTagFromLatestRedirect(r,"https://github.com/Sxd55/Nemesis-IME/releases/tag/v2026.12.18.3",tag,noRel)&&tag=="v2026.12.18.3"&&!noRel,"web redirect absolute URL parsed");
  Expect(detail::ExtractTagFromLatestRedirect(r,"/sxd55/nemesis-ime/releases/tag/v2026.12.19.1",tag,noRel)&&tag=="v2026.12.19.1"&&!noRel,"web redirect relative case-insensitive URL parsed");
  Expect(!detail::ExtractTagFromLatestRedirect(r,"https://github.com/Sxd55/Nemesis-IME/releases",tag,noRel)&&noRel,"web redirect empty releases detected");
  Expect(!detail::ExtractTagFromLatestRedirect(r,"https://evil.test/Sxd55/Nemesis-IME/releases/tag/v9.9.9",tag,noRel)&&!noRel,"web redirect untrusted host rejected");
  const std::string mf="{\"name\":\"Nemesis-Setup.exe\",\"bytes\":21011448,\"sha256\":\"2da213038d17ba3fba28683aea267d5015041aa834f7d72627f849fafdcb2251\",\"notes\":\"- 新增一键自动更新\\n- 修复剪贴板\"}";
  const std::string syn=detail::BuildSyntheticReleaseJson(r,"v2026.12.18.3",mf);
  Version inst;ParseVersion("2026.12.18.2",inst);
  Result sr=Interpret(r,inst,{200,0,syn});
  Expect(sr.status==Status::UpdateAvailable&&sr.version=="v2026.12.18.3"&&sr.assetSize==21011448&&sr.sha256=="2da213038d17ba3fba28683aea267d5015041aa834f7d72627f849fafdcb2251"&&sr.releaseNotes.find("新增一键自动更新")!=std::string::npos,"synthetic web fallback JSON parses cleanly through Interpret");
 }
 printf("PASS %u update service checks; zero actual network / no settings / no installer executed\n",count);return 0;
}
