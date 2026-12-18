// Tests the production TSF transaction implementation with controlled COM failures.
// All OS IPC/launching is disabled by commit-isolated-ipc.h; no real editor or user data.
#include <windows.h>
#include <msctf.h>
#include <string>
#include <vector>
#include <functional>
#include <unordered_map>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cstdio>
#include <cassert>
#include "../CandidateWindow.h"
#define private public
#include "../TextService.h"
#undef private
#include "../TextService.cpp"

HINSTANCE g_hInst = nullptr;
LONG g_cRefDll = 0;
void TipCrumb(const char*, ...) {}
static int liveComObjects=0;
struct ComLifetimeTracker { ComLifetimeTracker(){++liveComObjects;} ~ComLifetimeTracker(){--liveComObjects;} };

class Range;
struct DocState {
 std::wstring text; int writes=0;
 LONG selectionStart=0, selectionEnd=-1;
 bool failWrite=false, failCaret=false, failScope=false;
 bool privateScope=false, failRead=false, shortShift=false; int reads=0, shifts=0;
 bool transitory=false, ownEdit=false, readOnly=false, failStatus=false;
 std::vector<Range*> ranges;
 std::vector<int> formatting; // Character properties, including embedded-object identity.
 int writeAttempts=0, failWriteCall=0, failWriteFrom=0;
 void Replace(Range* writer,LONG start,LONG end,const WCHAR* replacement,LONG count);
};
#define UNKNOWN_IMPL(iface) \
 ComLifetimeTracker lifetimeTracker; \
 LONG refs=1; \
 HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void**p) override {if(!p)return E_INVALIDARG;*p=nullptr;if(id!=IID_IUnknown&&id!=__uuidof(iface))return E_NOINTERFACE;*p=static_cast<iface*>(this);AddRef();return S_OK;} \
 ULONG STDMETHODCALLTYPE AddRef() override {return ++refs;} \
 ULONG STDMETHODCALLTYPE Release() override {LONG n=--refs;if(!n)delete this;return n;}
#define STUB(name,args) HRESULT STDMETHODCALLTYPE name args override {return E_NOTIMPL;}

class Range final : public ITfRange {
public:
 DocState* doc; LONG start=0,end=0;
 TfGravity startGravity=TF_GRAVITY_BACKWARD,endGravity=TF_GRAVITY_FORWARD;
 Range(DocState* d,LONG a=0,LONG b=0):doc(d),start(a),end(b){doc->ranges.push_back(this);}
 ~Range(){auto& ranges=doc->ranges;ranges.erase(std::remove(ranges.begin(),ranges.end(),this),ranges.end());}
 UNKNOWN_IMPL(ITfRange)
 HRESULT STDMETHODCALLTYPE SetText(TfEditCookie,DWORD,const WCHAR* text,LONG count) override {
   ++doc->writeAttempts;
   if(doc->failWrite||doc->writeAttempts==doc->failWriteCall||(doc->failWriteFrom&&doc->writeAttempts>=doc->failWriteFrom))return E_FAIL;
   if(start<0||end<start||end>(LONG)doc->text.size())return E_FAIL;
   const LONG savedStart=start;doc->Replace(this,start,end,text,count);start=savedStart;end=start+count;++doc->writes;return S_OK;
 }
 HRESULT STDMETHODCALLTYPE GetText(TfEditCookie,DWORD flags,WCHAR* out,ULONG max,ULONG* count) override {
   ++doc->reads;if(doc->failRead){*count=0;return E_FAIL;}
   const LONG actualEnd=(flags&TF_TF_IGNOREEND)?(LONG)doc->text.size():end;
   if(start<0||actualEnd<start||actualEnd>(LONG)doc->text.size()){*count=0;return E_FAIL;}
   *count=(ULONG)std::min<LONG>(actualEnd-start,max);std::copy_n(doc->text.data()+start,*count,out);
   if(flags&TF_TF_MOVESTART)start+=*count;return S_OK;
 }
 HRESULT STDMETHODCALLTYPE Collapse(TfEditCookie,TfAnchor anchor) override {if(anchor==TF_ANCHOR_END)start=end;else end=start;return S_OK;}
 HRESULT STDMETHODCALLTYPE Clone(ITfRange** out) override {auto* cloned=new Range(doc,start,end);cloned->startGravity=startGravity;cloned->endGravity=endGravity;*out=cloned;return S_OK;}
 HRESULT STDMETHODCALLTYPE ShiftStart(TfEditCookie,LONG count,LONG* shifted,const TF_HALTCOND*) override {++doc->shifts;const LONG next=doc->shortShift?start:(std::max)(0L,(std::min)((LONG)doc->text.size(),start+count));*shifted=next-start;start=next;if(start>end)end=start;return S_OK;}
 HRESULT STDMETHODCALLTYPE ShiftEnd(TfEditCookie,LONG count,LONG* shifted,const TF_HALTCOND*) override {const LONG next=(std::max)(0L,(std::min)((LONG)doc->text.size(),end+count));*shifted=next-end;end=next;if(end<start)start=end;return S_OK;}
 STUB(GetFormattedText,(TfEditCookie,IDataObject**))
 STUB(GetEmbedded,(TfEditCookie,REFGUID,REFIID,IUnknown**))
 STUB(InsertEmbedded,(TfEditCookie,DWORD,IDataObject*))
 STUB(ShiftStartToRange,(TfEditCookie,ITfRange*,TfAnchor))
 STUB(ShiftEndToRange,(TfEditCookie,ITfRange*,TfAnchor))
 STUB(ShiftStartRegion,(TfEditCookie,TfShiftDir,BOOL*))
 STUB(ShiftEndRegion,(TfEditCookie,TfShiftDir,BOOL*))
 HRESULT STDMETHODCALLTYPE IsEmpty(TfEditCookie,BOOL* empty) override {*empty=start==end;return S_OK;}
 STUB(IsEqualStart,(TfEditCookie,ITfRange*,TfAnchor,BOOL*))
 STUB(IsEqualEnd,(TfEditCookie,ITfRange*,TfAnchor,BOOL*))
 HRESULT STDMETHODCALLTYPE CompareStart(TfEditCookie,ITfRange* other,TfAnchor anchor,LONG* delta) override {
   auto* range=static_cast<Range*>(other);*delta=start-(anchor==TF_ANCHOR_START?range->start:range->end);return S_OK;
 }
 HRESULT STDMETHODCALLTYPE CompareEnd(TfEditCookie,ITfRange* other,TfAnchor anchor,LONG* delta) override {
   auto* range=static_cast<Range*>(other);*delta=end-(anchor==TF_ANCHOR_START?range->start:range->end);return S_OK;
 }
 STUB(AdjustForInsert,(TfEditCookie,ULONG,BOOL*))
 HRESULT STDMETHODCALLTYPE GetGravity(TfGravity* first,TfGravity* last) override {*first=startGravity;*last=endGravity;return S_OK;}
 HRESULT STDMETHODCALLTYPE SetGravity(TfEditCookie,TfGravity first,TfGravity last) override {startGravity=first;endGravity=last;return S_OK;}
 STUB(GetContext,(ITfContext**))
};

void DocState::Replace(Range* writer,LONG first,LONG last,const WCHAR* replacement,LONG count){
 if(formatting.size()!=text.size())formatting.resize(text.size(),0);
 text.replace(first,last-first,replacement,count);
 formatting.erase(formatting.begin()+first,formatting.begin()+last);
 formatting.insert(formatting.begin()+first,count,0);
 const LONG delta=count-(last-first);
 const auto shift=[&](LONG position,TfGravity gravity){
   if(position<first)return position;
   if(position>last)return position+delta;
   if(first!=last&&position==last)return first+count;
   return first+(gravity==TF_GRAVITY_FORWARD?count:0);
 };
 for(auto* range:ranges)if(range!=writer){
   range->start=shift(range->start,range->startGravity);
   range->end=shift(range->end,range->endGravity);
   if(range->start>range->end)range->end=range->start;
 }
}

class PrivateScope final : public ITfInputScope {
public:
 UNKNOWN_IMPL(ITfInputScope)
 HRESULT STDMETHODCALLTYPE GetInputScopes(InputScope** scopes,UINT* count) override {
   *count=1;*scopes=(InputScope*)CoTaskMemAlloc(sizeof(InputScope));**scopes=IS_PRIVATE;return S_OK;
 }
 STUB(GetPhrase,(BSTR**,UINT*))
 STUB(GetRegularExpression,(BSTR*))
 STUB(GetSRGS,(BSTR*))
 STUB(GetXML,(BSTR*))
};
class ScopeProperty final : public ITfReadOnlyProperty {
public:
 UNKNOWN_IMPL(ITfReadOnlyProperty)
 STUB(GetType,(GUID*))
 STUB(EnumRanges,(TfEditCookie,IEnumTfRanges**,ITfRange*))
 HRESULT STDMETHODCALLTYPE GetValue(TfEditCookie,ITfRange*,VARIANT* value) override {
   VariantInit(value);value->vt=VT_UNKNOWN;value->punkVal=new PrivateScope;return S_OK;
 }
 STUB(GetContext,(ITfContext**))
};

class Context final : public ITfContext, public ITfSource {
public:
 DocState doc; bool refuseSync=false,delayAsync=false,refuseNestedSync=false,refuseAsync=false; int editDepth=0,rejectedNested=0; ITfEditSession* queued=nullptr;
 ITfTextEditSink* editSink=nullptr;
 ~Context(){assert(!queued);assert(!editSink);}
 ComLifetimeTracker lifetimeTracker;LONG refs=1;
 HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override {
   if(!out)return E_INVALIDARG;*out=nullptr;
   if(id==IID_IUnknown||id==IID_ITfContext)*out=static_cast<ITfContext*>(this);
   else if(id==IID_ITfSource)*out=static_cast<ITfSource*>(this);else return E_NOINTERFACE;
   AddRef();return S_OK;
 }
 ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
 ULONG STDMETHODCALLTYPE Release() override{LONG n=--refs;if(!n)delete this;return n;}
 HRESULT STDMETHODCALLTYPE AdviseSink(REFIID id,IUnknown* observer,DWORD* cookie) override {
   if(id!=IID_ITfTextEditSink||editSink)return E_FAIL;
   const HRESULT hr=observer->QueryInterface(id,reinterpret_cast<void**>(&editSink));
   if(SUCCEEDED(hr))*cookie=1;return hr;
 }
 HRESULT STDMETHODCALLTYPE UnadviseSink(DWORD cookie) override {
   if(cookie!=1||!editSink)return E_FAIL;auto* sink=editSink;editSink=nullptr;sink->Release();return S_OK;
 }
 HRESULT STDMETHODCALLTYPE RequestEditSession(TfClientId,ITfEditSession* edit,DWORD flags,HRESULT* hr) override {
   if(refuseSync&&(flags&TF_ES_SYNC)){*hr=TF_E_SYNCHRONOUS;return S_OK;}
   if(refuseAsync&&!(flags&TF_ES_SYNC)){*hr=E_FAIL;return S_OK;}
   if(refuseNestedSync&&editDepth&&(flags&TF_ES_SYNC)){++rejectedNested;*hr=TF_E_LOCKED;return S_OK;}
   if(delayAsync&&!(flags&TF_ES_SYNC)){assert(!queued);queued=edit;edit->AddRef();*hr=TF_S_ASYNC;return S_OK;}
   ++editDepth;*hr=edit->DoEditSession(1);--editDepth;return S_OK;
 }
 HRESULT Complete(){assert(queued);ITfEditSession* edit=queued;queued=nullptr;++editDepth;HRESULT hr=edit->DoEditSession(1);--editDepth;edit->Release();return hr;}
 HRESULT STDMETHODCALLTYPE GetStatus(TF_STATUS* status) override {*status={};if(doc.failStatus)return E_FAIL;if(doc.transitory)status->dwStaticFlags=TS_SS_TRANSITORY;if(doc.readOnly)status->dwDynamicFlags=TS_SD_READONLY;return S_OK;}
 HRESULT STDMETHODCALLTYPE GetSelection(TfEditCookie,ULONG,ULONG,TF_SELECTION* selection,ULONG* fetched) override {
   selection->range=new Range(&doc,doc.selectionStart,doc.selectionEnd<0?(LONG)doc.text.size():doc.selectionEnd);selection->style={TF_AE_NONE,FALSE};*fetched=1;return S_OK;
 }
 HRESULT STDMETHODCALLTYPE SetSelection(TfEditCookie,ULONG,const TF_SELECTION* selection) override {
   if(doc.failCaret)return E_FAIL;auto* range=static_cast<Range*>(selection->range);doc.selectionStart=range->start;doc.selectionEnd=range->end;return S_OK;
 }
 HRESULT STDMETHODCALLTYPE GetAppProperty(REFGUID,ITfReadOnlyProperty** property) override {
   *property=nullptr;if(doc.failScope)return E_FAIL;
   if(doc.privateScope){*property=new ScopeProperty;return S_OK;}return S_FALSE;
 }
 HRESULT STDMETHODCALLTYPE InWriteSession(TfClientId,BOOL* mine) override {*mine=doc.ownEdit;return S_OK;}
 STUB(GetStart,(TfEditCookie,ITfRange**))
 STUB(GetEnd,(TfEditCookie,ITfRange**))
 STUB(GetActiveView,(ITfContextView**))
 STUB(EnumViews,(IEnumTfContextViews**))
 STUB(GetProperty,(REFGUID,ITfProperty**))
 STUB(TrackProperties,(const GUID**,ULONG,const GUID**,ULONG,ITfReadOnlyProperty**))
 STUB(EnumProperties,(IEnumTfProperties**))
 STUB(GetDocumentMgr,(ITfDocumentMgr**))
 STUB(CreateRangeBackup,(TfEditCookie,ITfRange*,ITfRangeBackup**))
};

class Document final : public ITfDocumentMgr {
public:
 ITfContext* context=nullptr;
 UNKNOWN_IMPL(ITfDocumentMgr)
 HRESULT STDMETHODCALLTYPE GetTop(ITfContext** out) override {*out=context;if(context)context->AddRef();return context?S_OK:E_FAIL;}
 STUB(CreateContext,(TfClientId,DWORD,IUnknown*,ITfContext**,TfEditCookie*))
 STUB(Push,(ITfContext*))
 STUB(Pop,(DWORD))
 STUB(GetBase,(ITfContext**))
 STUB(EnumContexts,(IEnumTfContexts**))
};
class Manager final : public ITfThreadMgr {
public:
 Document* doc=new Document;
 ~Manager(){doc->Release();}
 UNKNOWN_IMPL(ITfThreadMgr)
 HRESULT STDMETHODCALLTYPE GetFocus(ITfDocumentMgr** out) override {*out=doc;doc->AddRef();return S_OK;}
 STUB(Activate,(TfClientId*))
 STUB(Deactivate,())
 STUB(CreateDocumentMgr,(ITfDocumentMgr**))
 STUB(EnumDocumentMgrs,(IEnumTfDocumentMgrs**))
 STUB(SetFocus,(ITfDocumentMgr*))
 STUB(AssociateFocus,(HWND,ITfDocumentMgr*,ITfDocumentMgr**))
 STUB(IsThreadFocus,(BOOL*))
 STUB(GetFunctionProvider,(REFCLSID,ITfFunctionProvider**))
 STUB(EnumFunctionProviders,(IEnumTfFunctionProviders**))
 STUB(GetGlobalCompartment,(ITfCompartmentMgr**))
};

class Composition final : public ITfComposition {
public:
 CTextService* service; DocState* doc; int ends=0;
 Composition(CTextService* s,DocState* d):service(s),doc(d){}
 UNKNOWN_IMPL(ITfComposition)
 HRESULT STDMETHODCALLTYPE GetRange(ITfRange** out) override {*out=new Range(doc,0,(LONG)doc->text.size());return S_OK;}
 HRESULT STDMETHODCALLTYPE EndComposition(TfEditCookie ec) override {++ends;return service->OnCompositionTerminated(ec,this);}
 STUB(ShiftStart,(TfEditCookie,ITfRange*))
 STUB(ShiftEnd,(TfEditCookie,ITfRange*))
};

struct Fixture {
 CTextService* tip=new CTextService;
 Context* context=new Context;
 Manager* manager=new Manager;
 Fixture(){manager->doc->context=context;tip->_pTIM=manager;manager->AddRef();tip->_tid=1;}
 ~Fixture(){assert(!context->queued);tip->_pTIM->Release();tip->_pTIM=nullptr;tip->_tid=0;tip->Release();context->Release();manager->Release();assert(g_cRefDll==0);assert(liveComObjects==0);}
 void Anchor(){tip->_RememberShownContext(context);tip->_shownAnchor=new Range(&context->doc,context->doc.selectionStart,context->doc.selectionEnd<0?(LONG)context->doc.text.size():context->doc.selectionEnd);}
 void Candidate(bool explicitSelection=true,bool mouse=false){tip->_compose="nihao";tip->_candsAll={L"你好"};tip->_candPy={"ni hao"};tip->_candRemain={""};if(mouse)Anchor();tip->_CommitGlobal(context,0,explicitSelection,mouse);}
};

static HWND Receiver(){
 HWND result=nullptr;
 EnumThreadWindows(GetCurrentThreadId(),[](HWND hwnd,LPARAM value)->BOOL{
   wchar_t name[80]={};GetClassNameW(hwnd,name,80);
   if(wcscmp(name,L"MMfreeCandidateWindow"))return TRUE;
   *(HWND*)value=hwnd;return FALSE;
 },(LPARAM)&result);assert(result);return result;
}

static long long SavedStrong(CTextService* tip,const std::string& pinyin,const std::wstring& text){
 static unsigned serial=0;
 const auto file=std::filesystem::absolute(std::filesystem::path(L"artifacts/local-memory-commit")/(L"计数-"+std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(++serial)+L".tsv"));
 if(tip->_userWordsPath.empty())tip->_userWordsPath=file.u8string();
 assert(tip->_lexicon.SaveUserWords(tip->_userWordsPath));py::memory::Store store(2);assert(store.Load(tip->_userWordsPath));
 auto* row=store.Find({pinyin,Utf8Of(text)});return row?row->strong:0;
}

static void BindSyntheticMemory(Fixture& f){
 static unsigned serial=0;
 const auto base=std::filesystem::absolute(std::filesystem::path(L"artifacts/local-memory-commit")/
     (L"撤销隔离-"+std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(++serial)));
 std::filesystem::create_directories(base);
 f.tip->_learnPath=(base/L"learn.tsv").u8string();
 f.tip->_userWordsPath=(base/L"words.tsv").u8string();
 f.tip->_userBigramsPath=(base/L"bigrams.tsv").u8string();
 assert(f.tip->_engine.Load(f.tip->_learnPath));
 assert(f.tip->_lexicon.LoadUserWords(f.tip->_userWordsPath));
 assert(f.tip->_lexicon.LoadUserBigrams(f.tip->_userBigramsPath));
}

static std::pair<long long,long long> WordEvidence(Fixture& f,const std::string& pinyin,const std::wstring& word){
 assert(f.tip->_lexicon.SaveUserWords(f.tip->_userWordsPath));
 py::memory::Store store(2);assert(store.Load(f.tip->_userWordsPath));
 const auto* row=store.Find({pinyin,Utf8Of(word)});
 return row?std::make_pair(row->strong,row->weak):std::make_pair(0LL,0LL);
}

int wmain(){
 int cases=0;
 {Fixture f;f.context->doc.failWrite=true;f.Candidate();assert(f.tip->_compose=="nihao");assert(f.context->doc.writes==0);assert(f.tip->_lexicon.PendingUserWords()==0);assert(f.tip->_engine.PendingLearn()==0);++cases;}
 {Fixture f;f.context->refuseSync=true;f.Candidate();assert(f.tip->_compose=="nihao");assert(!f.tip->_pendingCommitId);assert(f.context->doc.writes==0);assert(!f.tip->_lexicon.PendingUserWords());++cases;}
 {Fixture f;f.Candidate();assert(f.context->doc.text==L"你好");assert(f.context->doc.writes==1);assert(f.tip->_compose.empty());assert(f.tip->_lexicon.PendingUserWords()==1);assert(f.tip->_lastCommitId);assert(f.tip->_lastCommitRange);++cases;}
 {Fixture f;f.context->doc.failCaret=true;f.Candidate();assert(f.context->doc.writes==1);assert(f.tip->_compose.empty());f.tip->_CommitGlobal(f.context,0,true);assert(f.context->doc.writes==1);++cases;}
 {Fixture f;f.context->delayAsync=true;f.Candidate(true,true);assert(f.tip->_compose=="nihao");assert(!f.context->doc.writes);assert(!f.tip->_lexicon.PendingUserWords());assert(SUCCEEDED(f.context->Complete()));assert(f.context->doc.writes==1);assert(f.tip->_compose.empty());assert(f.tip->_lexicon.PendingUserWords()==1);++cases;}
 {Fixture f;f.context->delayAsync=true;f.Candidate(true,true);f.tip->_CommitGlobal(f.context,0,true,true);assert(f.context->queued);f.context->Complete();assert(f.context->doc.writes==1);assert(f.tip->_lexicon.PendingUserWords()==1);++cases;}
 {Fixture f;f.context->delayAsync=true;f.Candidate(true,true);++f.tip->_stateEpoch;f.tip->_compose="hao";assert(f.context->Complete()==E_ABORT);assert(!f.context->doc.writes);assert(f.tip->_compose=="hao");assert(!f.tip->_lexicon.PendingUserWords());++cases;}
 {Fixture f;f.context->delayAsync=true;f.Candidate(true,true);f.manager->doc->context=nullptr;assert(f.context->Complete()==E_ABORT);assert(!f.context->doc.writes);assert(f.tip->_compose=="nihao");++cases;}
 {Fixture f;f.context->delayAsync=true;f.Candidate(true,true);f.tip->OnSetFocus(FALSE);assert(f.context->Complete()==E_ABORT);assert(!f.context->doc.writes);assert(!f.tip->_lastCommitId);++cases;}
 {Fixture f;f.context->doc.failScope=true;f.tip->_lastCommittedPy="private";f.Candidate();assert(f.context->doc.writes==1);assert(!f.tip->_lexicon.PendingUserWords());assert(!f.tip->_engine.PendingLearn());assert(f.tip->_lastCommittedPy.empty());assert(!f.tip->_lastCommitId);++cases;}
 {Fixture f;f.Candidate(false);assert(f.context->doc.writes==1);assert(!f.tip->_compose.size());auto first=f.tip->_lexicon.PendingUserWords();assert(first);++cases;}
 {Fixture f;f.context->doc.text=L"nihao";auto comp=new Composition(f.tip,&f.context->doc);f.tip->_pComposition=comp;comp->AddRef();f.tip->_stepCommittedText=L"我";f.tip->_stepCommittedPy="wo";f.Candidate();assert(comp->ends==1);assert(f.tip->_pComposition==nullptr);assert(f.tip->_lastCommittedPy=="wo ni hao");assert(f.context->doc.text==L"你好");comp->Release();++cases;}
 {Fixture f;f.context->delayAsync=true;f.Anchor();f.tip->_assoc={L"世界",L"朋友"};f.tip->_OnCandidatePicked(1);assert(f.context->queued);f.context->Complete();assert(f.context->doc.text==L"朋友");assert(f.tip->_assoc.empty());assert(!f.tip->_lexicon.PendingUserWords());++cases;}
 {Fixture f;f.context->delayAsync=true;f.Candidate(true,true);const LONG held=f.tip->_cRef;assert(held>=2);f.context->Complete();assert(f.tip->_cRef==1);++cases;}
 {Fixture f;f.context->delayAsync=true;f.Candidate(true,true);f.context->doc.selectionStart=1;f.context->doc.selectionEnd=1;assert(f.context->Complete()==E_ABORT);assert(!f.context->doc.writes);assert(!f.tip->_pendingCommitId);++cases;}
 {Fixture f;f.tip->_compose="nihao";f.tip->_candsAll={L"你好"};f.tip->_CommitGlobal(f.context,0,true,true);assert(!f.context->queued);assert(!f.context->doc.writes);++cases;}
 {Fixture f;f.context->doc.privateScope=true;f.tip->_lastCommittedPy="old context";f.Candidate();assert(f.context->doc.writes==1);assert(!f.tip->_lexicon.PendingUserWords());assert(!f.tip->_engine.PendingLearn());assert(f.tip->_lastCommittedPy.empty());++cases;}
 {Fixture f;f.tip->_learningStorageReady=false;f.tip->_memoryReloadPending=true;f.Candidate();assert(f.context->doc.writes==1);assert(!f.tip->_lexicon.PendingUserWords());assert(!f.tip->_engine.PendingLearn());++cases;}
 {Fixture f;f.tip->_memoryReloadPending=true;f.Candidate();assert(f.context->doc.writes==1);assert(f.tip->_lexicon.PendingUserWords()==1);++cases;}
 {Fixture f;f.tip->_learningBlocklistReady=false;f.Candidate();assert(f.context->doc.writes==1);assert(!f.tip->_lexicon.PendingUserWords());++cases;}
 {Fixture f;f.tip->_learningBlockedText.insert("你好");f.Candidate();assert(f.context->doc.writes==1);assert(!f.tip->_lexicon.PendingUserWords());assert(!f.tip->_engine.PendingLearn());++cases;}
 {Fixture f;f.tip->_learningBlockedText.insert("我");f.tip->_compose="wohao";f.tip->_candsAll={L"我"};f.tip->_candPy={"wo"};f.tip->_candRemain={"hao"};f.tip->_CommitGlobal(f.context,0,true);assert(f.tip->_compose=="hao");assert(!f.tip->_stepLearningAllowed);f.tip->_candsAll={L"好"};f.tip->_candPy={"hao"};f.tip->_candRemain={""};f.tip->_CommitGlobal(f.context,0,false);assert(!f.tip->_lexicon.PendingUserWords());assert(f.tip->_lastCommittedPy.empty());++cases;}
 {Fixture f;f.tip->_stepCommittedText=L"我";f.tip->_stepCommittedPy="wo";f.tip->_stepSegments=1;f.tip->_stepExplicitSelection=true;f.Candidate(false);assert(f.tip->_lexicon.LookupUserWords("wo ni hao")==std::vector<std::wstring>{L"我你好"});++cases;}
 {Fixture f;auto* other=new Context;auto* comp=new Composition(f.tip,&other->doc);f.tip->_pComposition=comp;f.tip->_compositionContext=other;other->AddRef();f.Candidate();assert(!f.context->doc.writes);assert(!other->doc.writes);assert(f.tip->_compose=="nihao");f.tip->_ReleaseCompositionReference();other->Release();++cases;}
 {
  Fixture f;assert(f.tip->_lexicon.Load("tip_lex.dat"));f.context->delayAsync=true;f.context->refuseNestedSync=true;f.Anchor();
  f.tip->_compose="wohao";f.tip->_candsAll={L"我"};f.tip->_candPy={"wo"};f.tip->_candRemain={"hao"};f.tip->_CommitGlobal(f.context,0,true,true);assert(f.context->queued);assert(SUCCEEDED(f.context->Complete()));
  assert(f.tip->_compose=="hao");assert(f.tip->_shownAnchor);assert(f.tip->_shownContext==f.context);assert(f.context->rejectedNested==0);
  f.tip->_candsAll={L"好"};f.tip->_candPy={"hao"};f.tip->_candRemain={""};f.tip->_OnCandidatePicked(0);assert(f.context->queued);assert(SUCCEEDED(f.context->Complete()));assert(f.context->doc.text==L"我好");assert(f.context->doc.writes==2);assert(f.tip->_compose.empty());assert(f.tip->_lexicon.LookupUserWords("wo hao")==std::vector<std::wstring>{L"我好"});++cases;
 }
 {Fixture f;f.Candidate();assert(SavedStrong(f.tip,"ni hao",L"你好")==1);++cases;}
 {
  Fixture f;assert(f.tip->_lexicon.Load("tip_lex.dat"));f.tip->_compose="wohao";f.tip->_candsAll={L"我"};f.tip->_candPy={"wo"};f.tip->_candRemain={"hao"};f.tip->_CommitGlobal(f.context,0,true);
  assert(f.context->doc.text==L"我");assert(f.tip->_lexicon.LookupUserWords("wo")==std::vector<std::wstring>{L"我"});assert(!f.tip->_engine.PendingLearn());
  f.tip->_lastCfgCheck=GetTickCount64();BOOL eaten=FALSE;assert(SUCCEEDED(f.tip->_OnKeyDownImpl(f.context,VK_ESCAPE,0,&eaten)));assert(eaten);assert(f.tip->_compose.empty());assert(f.context->doc.text==L"我");assert(SavedStrong(f.tip,"wo",L"我")==1);++cases;
 }
 {
  Fixture f;assert(f.tip->_lexicon.Load("tip_lex.dat"));f.tip->_compose="wohao";f.tip->_candsAll={L"我"};f.tip->_candPy={"wo"};f.tip->_candRemain={"hao"};f.tip->_CommitGlobal(f.context,0,true);
  f.tip->_candsAll={L"好"};f.tip->_candPy={"hao"};f.tip->_candRemain={""};f.tip->_CommitGlobal(f.context,0,true);
  assert(f.context->doc.text==L"我好");assert(SavedStrong(f.tip,"wo hao",L"我好")==1);assert(SavedStrong(f.tip,"wo",L"我")==1);assert(SavedStrong(f.tip,"hao",L"好")==1);++cases;
 }
 {Fixture f;int picked=0;f.tip->_candWin.onPick=[&](int index){assert(index==0);++picked;};py::CandSpec spec;spec.items={L"合成测试"};RECT caret={0,0,1,10};f.tip->_candWin.Show(nullptr,caret,spec);HWND hwnd=Receiver();UINT pick=RegisterWindowMessageW(L"MMFREE_WEBUI_PICK_EVENT");SendMessageW(hwnd,pick,0,0);assert(!picked);SendMessageW(hwnd,pick,0,1);assert(picked==1);f.tip->_candWin.Hide();SendMessageW(hwnd,pick,0,1);assert(picked==1);f.tip->_candWin.Show(nullptr,caret,spec);SendMessageW(hwnd,pick,0,1);assert(picked==1);SendMessageW(hwnd,pick,0,3);assert(picked==2);++cases;}
 {
  Fixture f;const auto base=std::filesystem::absolute(std::filesystem::path(L"artifacts/local-memory-commit")/(L"隔离记忆-"+std::to_wstring(GetTickCount64())));std::filesystem::create_directories(base);
  f.tip->_learnPath=(base/L"learn.tsv").u8string();f.tip->_userWordsPath=(base/L"words.tsv").u8string();f.tip->_userBigramsPath=(base/L"bigrams.tsv").u8string();
  assert(f.tip->_engine.Load(f.tip->_learnPath));assert(f.tip->_lexicon.LoadUserWords(f.tip->_userWordsPath));assert(f.tip->_lexicon.LoadUserBigrams(f.tip->_userBigramsPath));f.Candidate();assert(f.tip->_lexicon.PendingUserWords());
  assert(py::memory::ClearStoreFile(f.tip->_learnPath));assert(py::memory::ClearStoreFile(f.tip->_userWordsPath));assert(py::memory::ClearStoreFile(f.tip->_userBigramsPath));
  SendMessageW(Receiver(),RegisterWindowMessageW(L"MMFREE_MEMORY_RELOAD"),0,0);assert(f.tip->_memoryReloadPending);assert(f.tip->_lexicon.PendingUserWords());
  f.tip->_FlushLearning();assert(f.tip->_memoryIo&&f.tip->_memoryIo->job.valid());
  // Only the test waits. Production timer callbacks poll without blocking.
  f.tip->_memoryIo->job.wait();f.tip->_FlushLearning(false);
  assert(!f.tip->_memoryReloadPending);assert(!f.tip->_lexicon.PendingUserWords());assert(!f.tip->_lexicon.UserWordCount());assert(!f.tip->_engine.EntryCount());++cases;
 }
 {
  Fixture f;int flushes=0;f.tip->_candWin.onIdleFlush=[&]{++flushes;};const ULONGLONG started=GetTickCount64();
  while(GetTickCount64()-started<1800){f.tip->_candWin.ScheduleIdleFlush();MsgWaitForMultipleObjects(0,nullptr,FALSE,20,QS_ALLINPUT);MSG msg;while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
  assert(flushes>=1);++cases;
 }
 // Explicit learning undo uses event receipts and leaves every character intact.
 {
  Fixture f;BindSyntheticMemory(f);f.Candidate();const auto token=f.tip->_lastUndoToken;
  assert(token&&f.tip->_CanUndoLearning());const auto text=f.context->doc.text;const int writes=f.context->doc.writes;
  f.tip->_RequestLearningUndo(token+1);assert(f.tip->_CanUndoLearning());
  f.tip->_RequestLearningUndo(token);assert(f.tip->_undoResult=="undone");assert(!f.tip->_CanUndoLearning());
  assert(f.context->doc.text==text&&f.context->doc.writes==writes);assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(0LL,0LL));
  f.tip->_RequestLearningUndo(token);assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(0LL,0LL));++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);f.Candidate(false);assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(0LL,1LL));
  const auto token=f.tip->_lastUndoToken;f.tip->_RequestLearningUndo(token);
  assert(f.tip->_undoResult=="undone");assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(0LL,0LL));assert(f.context->doc.writes==1);++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);f.Candidate();assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));
  f.tip->_RequestLearningUndo(f.tip->_lastUndoToken);assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(0LL,0LL));++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);f.Candidate();const auto token=f.tip->_lastUndoToken;
  py::Lexicon other;assert(other.LoadUserWords(f.tip->_userWordsPath));other.LearnWord("ni hao",L"你好",true);assert(other.SaveUserWords(f.tip->_userWordsPath));
  f.tip->_RequestLearningUndo(token);assert(f.tip->_undoResult=="undone");
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);f.tip->_lastCommittedPy="wo";f.Candidate();
  assert(f.tip->_lastLearningReceipts.size()==3);f.tip->_RequestLearningUndo(f.tip->_lastUndoToken);
  assert(!f.tip->_lexicon.UserBigramCount());assert(!f.tip->_engine.EntryCount());assert(f.context->doc.text==L"你好");++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);assert(f.tip->_lexicon.Load("tip_lex.dat"));
  f.tip->_compose="wohao";f.tip->_candsAll={L"我"};f.tip->_candPy={"wo"};f.tip->_candRemain={"hao"};f.tip->_CommitGlobal(f.context,0,true);
  const auto prefixToken=f.tip->_lastUndoToken;
  f.tip->_candsAll={L"好"};f.tip->_candPy={"hao"};f.tip->_candRemain={""};f.tip->_CommitGlobal(f.context,0,true);
  const auto finalToken=f.tip->_lastUndoToken;assert(finalToken!=prefixToken);const int writes=f.context->doc.writes;
  f.tip->_RequestLearningUndo(prefixToken);assert(f.tip->_CanUndoLearning());f.tip->_RequestLearningUndo(finalToken);
  assert(f.tip->_undoResult=="undone");assert(WordEvidence(f,"wo",L"我")==std::make_pair(1LL,0LL));
  assert(WordEvidence(f,"hao",L"好")==std::make_pair(0LL,0LL));assert(WordEvidence(f,"wo hao",L"我好")==std::make_pair(0LL,0LL));
  assert(f.context->doc.text==L"我好"&&f.context->doc.writes==writes);++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);assert(f.tip->_lexicon.Load("tip_lex.dat"));
  f.tip->_compose="wohao";f.tip->_candsAll={L"我"};f.tip->_candPy={"wo"};f.tip->_candRemain={"hao"};f.tip->_CommitGlobal(f.context,0,true);
  f.tip->_RequestLearningUndo(f.tip->_lastUndoToken);assert(f.tip->_undoResult=="undone");assert(!f.tip->_stepLearningAllowed);
  f.tip->_candsAll={L"好"};f.tip->_candPy={"hao"};f.tip->_candRemain={""};f.tip->_CommitGlobal(f.context,0,true);
  assert(WordEvidence(f,"wo hao",L"我好")==std::make_pair(0LL,0LL));assert(f.context->doc.text==L"我好");++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);f.Candidate();const auto token=f.tip->_lastUndoToken;
  assert(py::memory::ClearStoreFile(f.tip->_learnPath));assert(py::memory::ClearStoreFile(f.tip->_userWordsPath));assert(py::memory::ClearStoreFile(f.tip->_userBigramsPath));
  f.tip->_RequestLearningUndo(token);assert(f.tip->_undoResult=="expired");assert(!f.tip->_lastUndoToken);
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(0LL,0LL));assert(f.context->doc.writes==1);++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);f.Candidate();const auto token=f.tip->_lastUndoToken;
  assert(py::memory::ForgetFile(f.tip->_userWordsPath,2,{"ni hao",Utf8Of(L"你好")}));
  f.tip->_RequestLearningUndo(token);assert(f.tip->_undoResult=="expired");assert(!f.tip->_lastUndoToken);
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(0LL,0LL));assert(f.context->doc.text==L"你好");++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);f.Candidate();const auto previous=f.tip->_lastUndoToken;
  f.Candidate();const auto current=f.tip->_lastUndoToken;assert(current&&current!=previous);
  f.tip->_RequestLearningUndo(previous);assert(f.tip->_CanUndoLearning());f.tip->_RequestLearningUndo(current);
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));assert(f.context->doc.text==L"你好你好");++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);f.Candidate();const auto token=f.tip->_lastUndoToken;
  f.tip->_lastCfgCheck=GetTickCount64();BOOL eaten=TRUE;
  f.tip->_shortcutKeys.Note(VK_CONTROL,true);assert(SUCCEEDED(f.tip->_OnKeyDownImpl(f.context,'Z',0,&eaten)));assert(!eaten);
  f.tip->_shortcutKeys.Reset();assert(SUCCEEDED(f.tip->_OnKeyDownImpl(f.context,VK_BACK,0,&eaten)));
  assert(f.tip->_lastUndoToken==token);assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));assert(f.context->doc.writes==1);++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);f.Candidate();f.Anchor();f.context->delayAsync=true;const auto token=f.tip->_lastUndoToken;
  f.tip->_RequestLearningUndo(token);assert(f.context->queued);++f.tip->_stateEpoch;assert(f.context->Complete()==E_ABORT);
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));assert(!f.tip->_pendingUndoToken);++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);f.Candidate();f.Anchor();f.context->delayAsync=true;
  f.tip->_RequestLearningUndo(f.tip->_lastUndoToken);f.context->doc.selectionStart=0;f.context->doc.selectionEnd=0;
  assert(f.context->Complete()==E_ABORT);assert(f.tip->_undoResult=="expired");assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);f.Candidate();f.context->delayAsync=true;
  f.tip->_RequestLearningUndo(f.tip->_lastUndoToken);f.manager->doc->context=nullptr;assert(f.context->Complete()==E_ABORT);
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));assert(f.context->doc.writes==1);++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);f.Candidate();f.context->doc.privateScope=true;
  f.tip->_RequestLearningUndo(f.tip->_lastUndoToken);assert(f.tip->_undoResult=="private");assert(!f.tip->_lastUndoToken);
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);f.Candidate();f.tip->OnSetFocus(FALSE);assert(!f.tip->_CanUndoLearning());assert(!f.tip->_lastUndoToken);++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);f.Candidate();const auto token=f.tip->_lastUndoToken;
  f.tip->_compose="shi";f.tip->_UpdateCandidates();assert(f.tip->_CanUndoLearning());
  f.tip->_RequestLearningUndo(token);assert(f.tip->_undoResult=="undone");assert(f.tip->_compose=="shi");assert(f.context->doc.text==L"你好");++cases;
 }
 {
  Fixture f;int undo=0;f.tip->_candWin.onUndoLearning=[&](unsigned long token){assert(token==77);++undo;};
  py::CandSpec spec;spec.items={L"合成测试"};spec.undoAvailable=true;spec.undoToken=77;RECT caret={0,0,1,10};
  f.tip->_candWin.Show(nullptr,caret,spec);HWND hwnd=Receiver();const UINT message=RegisterWindowMessageW(L"MMFREE_MEMORY_UNDO");
  SendMessageW(hwnd,message,77,0);SendMessageW(hwnd,message,78,1);assert(!undo);SendMessageW(hwnd,message,77,1);assert(undo==1);
  f.tip->_candWin.Hide();SendMessageW(hwnd,message,77,1);assert(undo==1);++cases;
 }
 {
  Fixture f;BindSyntheticMemory(f);f.Candidate();const auto token=f.tip->_lastUndoToken;
  f.tip->_compose="shi";f.tip->_UpdateCandidates();f.context->refuseAsync=true;
  f.tip->_RequestLearningUndo(token);assert(f.tip->_undoResult=="retry"&&!f.tip->_pendingUndoToken&&f.tip->_CanUndoLearning());
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL)&&f.context->doc.writes==1);++cases;
 }
 printf("PASS %d controlled production commit cases; installed IPC/launching disabled; only synthetic artifact memory files used\n",cases);
 return 0;
}
