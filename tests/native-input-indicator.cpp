// Independent host contracts around the production TSF indicator and mode switch.
// Fake COM hosts and isolated IPC only; no user windows, profile or learning files.
#define wmain prior_commit_cases
#include "native-commit-transactions.cpp"
#undef wmain
#include <map>

class ModeCompartment final : public ITfCompartment, public ITfSource {
public:
    GUID guid; LONG refs=1, value=0; bool present=false, failWrite=false; int writes=0;
    ITfCompartmentEventSink* sink=nullptr;
    explicit ModeCompartment(REFGUID id):guid(id){}
    ~ModeCompartment(){assert(!sink);}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override {
        if(!out)return E_INVALIDARG;*out=nullptr;
        if(id==IID_IUnknown||id==IID_ITfCompartment)*out=static_cast<ITfCompartment*>(this);
        else if(id==IID_ITfSource)*out=static_cast<ITfSource*>(this);else return E_NOINTERFACE;
        AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{const auto n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE GetValue(VARIANT* out) override{VariantInit(out);if(present){out->vt=VT_I4;out->lVal=value;}return S_OK;}
    HRESULT STDMETHODCALLTYPE SetValue(TfClientId,const VARIANT* in) override{
        if(failWrite)return E_FAIL;assert(in->vt==VT_I4);value=in->lVal;present=true;++writes;
        auto* notify=sink;if(notify){notify->AddRef();notify->OnChange(guid);notify->Release();}return S_OK;
    }
    void Put(LONG v){VARIANT in{};in.vt=VT_I4;in.lVal=v;assert(SUCCEEDED(SetValue(1,&in)));}
    HRESULT STDMETHODCALLTYPE AdviseSink(REFIID id,IUnknown* p,DWORD* cookie) override{
        if(sink||id!=IID_ITfCompartmentEventSink)return E_FAIL;
        auto hr=p->QueryInterface(id,reinterpret_cast<void**>(&sink));if(SUCCEEDED(hr))*cookie=1;return hr;
    }
    HRESULT STDMETHODCALLTYPE UnadviseSink(DWORD cookie) override{
        if(cookie!=1||!sink)return E_FAIL;auto* old=sink;sink=nullptr;old->Release();return S_OK;
    }
};
struct GuidLess{bool operator()(const GUID&a,const GUID&b)const{return memcmp(&a,&b,sizeof(GUID))<0;}};
class ModeManager final : public ITfThreadMgr, public ITfCompartmentMgr, public ITfSource, public ITfLangBarItemMgr {
public:
    LONG refs=1;Document* doc;bool failAdd=false;int added=0,removed=0;
    ITfLangBarItem* item=nullptr;ITfThreadMgrEventSink* sink=nullptr;
    std::map<GUID,ModeCompartment*,GuidLess> compartments;
    explicit ModeManager(Document* d):doc(d){doc->AddRef();}
    ~ModeManager(){assert(!item&&!sink);doc->Release();for(auto& entry:compartments)entry.second->Release();}
    ModeCompartment* At(REFGUID guid){auto& p=compartments[guid];if(!p)p=new ModeCompartment(guid);return p;}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override{
        if(!out)return E_INVALIDARG;*out=nullptr;
        if(id==IID_IUnknown||id==IID_ITfThreadMgr)*out=static_cast<ITfThreadMgr*>(this);
        else if(id==IID_ITfCompartmentMgr)*out=static_cast<ITfCompartmentMgr*>(this);
        else if(id==IID_ITfSource)*out=static_cast<ITfSource*>(this);
        else if(id==IID_ITfLangBarItemMgr)*out=static_cast<ITfLangBarItemMgr*>(this);else return E_NOINTERFACE;
        AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{auto n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE GetFocus(ITfDocumentMgr** out) override{*out=doc;doc->AddRef();return S_OK;}
    HRESULT STDMETHODCALLTYPE IsThreadFocus(BOOL* out) override{*out=TRUE;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetCompartment(REFGUID guid,ITfCompartment** out) override{*out=At(guid);(*out)->AddRef();return S_OK;}
    HRESULT STDMETHODCALLTYPE AddItem(ITfLangBarItem* p) override{if(failAdd)return E_FAIL;assert(!item);item=p;p->AddRef();++added;return S_OK;}
    HRESULT STDMETHODCALLTYPE RemoveItem(ITfLangBarItem* p) override{assert(item==p);item=nullptr;p->Release();++removed;return S_OK;}
    HRESULT STDMETHODCALLTYPE AdviseSink(REFIID id,IUnknown* p,DWORD* cookie) override{
        if(sink||id!=IID_ITfThreadMgrEventSink)return E_FAIL;auto hr=p->QueryInterface(id,reinterpret_cast<void**>(&sink));if(SUCCEEDED(hr))*cookie=1;return hr;
    }
    HRESULT STDMETHODCALLTYPE UnadviseSink(DWORD cookie) override{assert(cookie==1&&sink);auto* old=sink;sink=nullptr;old->Release();return S_OK;}
    void Focus(){if(sink)sink->OnSetFocus(doc,nullptr);}
    STUB(Activate,(TfClientId*)) STUB(Deactivate,()) STUB(CreateDocumentMgr,(ITfDocumentMgr**))
    STUB(EnumDocumentMgrs,(IEnumTfDocumentMgrs**)) STUB(SetFocus,(ITfDocumentMgr*))
    STUB(AssociateFocus,(HWND,ITfDocumentMgr*,ITfDocumentMgr**)) STUB(GetFunctionProvider,(REFCLSID,ITfFunctionProvider**))
    STUB(EnumFunctionProviders,(IEnumTfFunctionProviders**)) STUB(GetGlobalCompartment,(ITfCompartmentMgr**))
    STUB(ClearCompartment,(TfClientId,REFGUID)) STUB(EnumCompartments,(IEnumGUID**))
    STUB(EnumItems,(IEnumTfLangBarItems**)) STUB(GetItem,(REFGUID,ITfLangBarItem**))
    STUB(AdviseItemSink,(ITfLangBarItemSink*,DWORD*,REFGUID)) STUB(UnadviseItemSink,(DWORD))
    STUB(GetItemFloatingRect,(DWORD,REFGUID,RECT*)) STUB(GetItemsStatus,(ULONG,const GUID*,DWORD*))
    STUB(GetItemNum,(ULONG*)) STUB(GetItems,(ULONG,ITfLangBarItem**,TF_LANGBARITEMINFO*,DWORD*,ULONG*))
    STUB(AdviseItemsSink,(ULONG,ITfLangBarItemSink**,const GUID*,DWORD*)) STUB(UnadviseItemsSink,(ULONG,DWORD*))
};
class ModeSink final : public ITfLangBarItemSink {
public:
    UNKNOWN_IMPL(ITfLangBarItemSink)
    int updates=0;DWORD flags=0;std::function<void()> action;
    HRESULT STDMETHODCALLTYPE OnUpdate(DWORD f) override{++updates;flags|=f;if(action){auto once=std::move(action);action=nullptr;once();}return S_OK;}
};
struct ModeFixture {
    Fixture f; ModeManager* manager; InputModeIndicator* item=nullptr;
    ModeFixture(bool attach=true):manager(new ModeManager(f.manager->doc)){
        f.tip->_pTIM->Release();f.tip->_pTIM=manager;manager->AddRef();f.tip->_lexFailed=false;
        if(attach)Attach();
    }
    void Attach(){f.tip->_InitInputModeIndicator();item=f.tip->_inputModeIndicator;}
    ~ModeFixture(){f.tip->_RemoveInputModeIndicator();assert(!manager->item&&!manager->sink);manager->Release();}
    bool English(){BSTR text=nullptr;assert(SUCCEEDED(item->GetText(&text)));bool en=wcscmp(text,L"英")==0;SysFreeString(text);return en;}
    DWORD Status(){DWORD value=0;assert(SUCCEEDED(item->GetStatus(&value)));return value;}
    void Click(){assert(SUCCEEDED(item->OnClick(TF_LBI_CLK_LEFT,{},nullptr)));}
    void Shift(){f.tip->_lastShiftToggle=0;f.tip->_shiftHold=true;f.tip->_shiftDownTick=GetTickCount64();f.tip->_shiftDirty=false;f.tip->_shiftComboPending=false;f.tip->_TryShiftToggle(f.context,"fixture",VK_SHIFT);}
};
static int cases=0,failures=0;
static void Check(bool ok,const char* label){++cases;if(!ok)++failures;printf("%s %s\n",ok?"PASS":"FAIL",label);}
int wmain(){
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    {ModeFixture x;Check(x.item&&x.manager->added==1&&!x.English(),"one native item, Chinese default");
     TF_LANGBARITEMINFO info{};x.item->GetInfo(&info);Check(info.guidItem==GUID_LBI_INPUTMODE&&info.clsidService==CLSID_TextService&&(info.dwStyle&TF_LBI_STYLE_TEXTCOLORICON),"Windows input-mode identity and recolour contract");
     Check(!x.Status(),"editable foreground is enabled");x.Click();
     Check(x.English()&&x.f.tip->_enMode,"click changes actual engine and indicator together");
     Check(x.manager->At(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE)->value==0&&!(x.manager->At(GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION)->value&TF_CONVERSIONMODE_NATIVE),"English published to both system compartments");
     BOOL eaten=TRUE;x.f.tip->OnTestKeyDown(x.f.context,'A',0,&eaten);Check(!eaten,"English mode passes app key through");
     x.Shift();Check(!x.English()&&!x.f.tip->_enMode,"Shift updates taskbar back to Chinese");
     x.f.tip->OnTestKeyDown(x.f.context,'A',0,&eaten);Check(eaten,"Chinese mode resumes ordinary pinyin");
     x.item->OnClick(TF_LBI_CLK_RIGHT,{},nullptr);Check(!x.English(),"right click does not change mode");}
    {ModeFixture x;auto* open=x.manager->At(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE);auto* conv=x.manager->At(GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION);
     conv->Put(TF_CONVERSIONMODE_NATIVE|TF_CONVERSIONMODE_FULLSHAPE);x.Click();
     Check(conv->value==TF_CONVERSIONMODE_FULLSHAPE,"unrelated conversion bits are preserved");
     open->Put(1);Check(!x.English()&&!x.f.tip->_enMode&&(conv->value&TF_CONVERSIONMODE_NATIVE),"external open state reaches engine and conversion");
     conv->Put(TF_CONVERSIONMODE_FULLSHAPE);Check(x.English()&&x.f.tip->_enMode&&open->value==0,"external conversion state reaches engine and open state");}
    {ModeFixture x(false);x.manager->At(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE)->Put(0);x.Attach();Check(x.English()&&x.f.tip->_enMode,"activation honors existing English compartment");}
    {ModeFixture x;for(auto guid:{GUID_COMPARTMENT_KEYBOARD_DISABLED,GUID_COMPARTMENT_EMPTYCONTEXT}){
       x.manager->At(guid)->Put(1);x.Click();Check((x.Status()&TF_LBI_STATUS_DISABLED)&&!x.English(),"disabled or empty thread ignores click");x.manager->At(guid)->Put(0);}
     x.f.context->doc.readOnly=true;x.Click();Check((x.Status()&TF_LBI_STATUS_DISABLED)&&!x.English(),"readonly editor cannot toggle from taskbar");
     x.f.context->doc.readOnly=false;x.f.context->doc.failStatus=true;x.Click();Check((x.Status()&TF_LBI_STATUS_DISABLED)&&!x.English(),"unknown editability stays disabled");
     x.f.context->doc.failStatus=false;x.manager->doc->context=nullptr;x.manager->Focus();x.Click();Check((x.Status()&TF_LBI_STATUS_DISABLED)&&!x.English(),"no focused context cannot toggle");
     x.manager->doc->context=x.f.context;x.manager->Focus();Check(!x.Status(),"focus restoration re-enables item");
     x.item->SetForeground(false);x.Click();Check(!x.English()&&(x.Status()&TF_LBI_STATUS_DISABLED),"background service cannot toggle");
     x.item->SetForeground(true);x.item->Show(FALSE);Check(x.Status()&TF_LBI_STATUS_HIDDEN,"shell hide request is respected");x.item->Show(TRUE);}
    {ModeFixture x;x.f.tip->_compose="nihao";x.Click();Check(x.English()&&x.f.context->doc.text==L"nihao"&&x.f.context->doc.writes==1&&x.f.tip->_compose.empty(),"taskbar commits raw composition exactly once then changes mode");
     Check(!x.f.tip->_lexicon.PendingUserWords()&&!x.f.tip->_engine.PendingLearn(),"raw mode switch creates no false personal learning");}
    {ModeFixture x;x.f.tip->_compose="nihao";x.f.context->doc.failWrite=true;x.Click();Check(!x.English()&&!x.f.tip->_enMode&&x.f.tip->_compose=="nihao"&&!x.f.context->doc.writes,"write failure preserves mode and pending input");
     x.manager->At(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE)->Put(0);Check(!x.English()&&x.manager->At(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE)->value==1,"failed external mode transition restores system state");}
    {ModeFixture x;x.f.tip->_compose="nihao";x.f.context->refuseSync=true;x.Click();Check(!x.English()&&x.f.tip->_compose=="nihao"&&!x.f.context->queued,"refused edit lock does not lose composition or queue late writes");}
    {ModeFixture x;x.f.tip->_compose="nihao";x.f.Anchor();auto* next=new Context;
     x.manager->doc->context=next;x.manager->Focus();x.Click();
     Check(!x.f.tip->_enMode&&x.f.tip->_compose=="nihao"&&!next->doc.writes&&!x.f.context->doc.writes,"new focused field cannot receive old field composition");
     x.manager->doc->context=x.f.context;x.manager->Focus();next->Release();}
    {ModeFixture x;x.f.tip->_compose="nihao";x.f.context->doc.failCaret=true;x.Click();x.Click();
     Check(!x.English()&&x.f.context->doc.writes==1&&x.f.context->doc.text==L"nihao","caret failure after successful commit never duplicates text");}
    {ModeFixture x;x.f.context->delayAsync=true;x.f.Candidate(true,true);Check(x.f.context->queued!=nullptr,"pending mouse commit fixture established");
     x.f.tip->_compose.clear();x.Click();Check(x.English()&&x.f.context->Complete()==E_ABORT&&!x.f.context->doc.writes,"mode transition invalidates older queued mouse transaction");}
    {ModeFixture x;auto* sink=new ModeSink;DWORD cookie=0,second=0;
     Check(SUCCEEDED(x.item->AdviseSink(IID_ITfLangBarItemSink,sink,&cookie)),"shell subscription accepted");
     Check(x.item->AdviseSink(IID_ITfLangBarItemSink,sink,&second)==CONNECT_E_ADVISELIMIT,"duplicate shell subscription rejected");
     Check(x.item->UnadviseSink(cookie+1)==CONNECT_E_NOCONNECTION,"wrong subscription cookie rejected");
     x.Click();Check(sink->updates&&(sink->flags&TF_LBI_ICON)&&(sink->flags&TF_LBI_TOOLTIP),"mode change sends icon and accessibility updates");
     sink->action=[&]{assert(SUCCEEDED(x.item->UnadviseSink(cookie)));};x.Click();Check(sink->refs==1,"reentrant unsubscribe retains sink for callback duration");sink->Release();}
    {ModeFixture x;auto* sink=new ModeSink;DWORD cookie=0;bool ownerHeld=false;
     x.item->AdviseSink(IID_ITfLangBarItemSink,sink,&cookie);
     sink->action=[&]{ownerHeld=x.f.tip->_cRef>=2;x.f.tip->_RemoveInputModeIndicator();};
     x.Click();Check(ownerHeld&&!x.f.tip->_inputModeIndicator&&x.f.tip->_enMode&&sink->refs==1,"mode callback protects owner through reentrant disconnect");sink->Release();}
    {ModeFixture x(false);x.manager->failAdd=true;x.Attach();Check(!x.item&&!x.manager->item&&!x.manager->sink,"item-add failure cleans up without blocking typing");}
    {ModeFixture x;x.item->AddRef();auto* late=x.item;x.f.tip->_RemoveInputModeIndicator();late->OnClick(TF_LBI_CLK_LEFT,{},nullptr);DWORD s=0;late->GetStatus(&s);
     Check((s&TF_LBI_STATUS_DISABLED)&&!x.f.tip->_enMode,"shell-held item is inert after service disconnect");late->Release();}
    {for(int n=0;n<40;++n){ModeFixture x;x.Click();x.Shift();}Check(g_cRefDll==0&&liveComObjects==0,"40 attach/detach owners leave no COM or DLL references");}
    {for(int size:{16,20,24,32,48})for(bool english:{false,true}){
       HICON icon=InputModeIndicator::CreateModeIcon(english,size,size);ICONINFO ii{};bool valid=icon&&GetIconInfo(icon,&ii);BITMAP bitmap{};
       if(ii.hbmMask)GetObject(ii.hbmMask,sizeof(bitmap),&bitmap);
       Check(valid&&!ii.hbmColor&&bitmap.bmWidth==size&&bitmap.bmHeight==size*2,"DPI-sized monochrome mode icon has transparent mask");
       if(ii.hbmMask)DeleteObject(ii.hbmMask);if(ii.hbmColor)DeleteObject(ii.hbmColor);if(icon)DestroyIcon(icon);
     }
     const DWORD before=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
     for(int i=0;i<1000;++i){HICON icon=InputModeIndicator::CreateModeIcon(i%2,24,24);assert(icon);DestroyIcon(icon);}
     Check(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)==before,"1000 icon requests do not leak GDI objects");}
    Check(g_cRefDll==0&&liveComObjects==0,"all fixtures released");
    CoUninitialize();printf("%d/%d native input indicator checks passed\n",cases-failures,cases);return failures?1:0;
}
