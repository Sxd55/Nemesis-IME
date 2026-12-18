// The host, not the TIP, performs every simulated deletion/restoration below.
// Live ranges retain gravity; the observer receives only synthetic edit records.
#define wmain PreviousCommitTestMain
#include "native-commit-transactions.cpp"
#undef wmain

class ChangedRanges final : public IEnumTfRanges {
public:
 DocState* doc;LONG first,last;bool delivered=false;
 ChangedRanges(DocState* d,LONG a,LONG b):doc(d),first(a),last(b){}
 UNKNOWN_IMPL(IEnumTfRanges)
 HRESULT STDMETHODCALLTYPE Next(ULONG count,ITfRange** out,ULONG* fetched) override {
  *fetched=0;if(!count||delivered)return S_FALSE;out[0]=new Range(doc,first,last);*fetched=1;delivered=true;return count==1?S_OK:S_FALSE;
 }
 HRESULT STDMETHODCALLTYPE Clone(IEnumTfRanges** out) override {auto* copy=new ChangedRanges(doc,first,last);copy->delivered=delivered;*out=copy;return S_OK;}
 HRESULT STDMETHODCALLTYPE Reset() override {delivered=false;return S_OK;}
 HRESULT STDMETHODCALLTYPE Skip(ULONG) override {delivered=true;return S_OK;}
};
class EditRecord final : public ITfEditRecord {
public:
 DocState* doc;LONG first,last;bool text;
 EditRecord(DocState* d,LONG a,LONG b,bool changed=true):doc(d),first(a),last(b),text(changed){}
 UNKNOWN_IMPL(ITfEditRecord)
 HRESULT STDMETHODCALLTYPE GetSelectionStatus(BOOL* changed) override {*changed=TRUE;return S_OK;}
 HRESULT STDMETHODCALLTYPE GetTextAndPropertyUpdates(DWORD flags,const GUID**,ULONG count,IEnumTfRanges** out) override {
  assert(flags==TF_GTP_INCL_TEXT&&count==0);auto* ranges=new ChangedRanges(doc,first,last);ranges->delivered=!text;*out=ranges;return S_OK;
 }
};
static void Notify(Fixture& f,LONG first,LONG last,bool text=true){
 auto* record=new EditRecord(&f.context->doc,first,last,text);
 auto* sink=f.context->editSink;
 if(sink){sink->AddRef();assert(SUCCEEDED(sink->OnEndEdit(f.context,1,record)));sink->Release();}
 record->Release();
}
static void HostReplace(Fixture& f,LONG first,LONG last,const std::wstring& text){
 auto* range=new Range(&f.context->doc,first,last);assert(SUCCEEDED(range->SetText(1,0,text.data(),(LONG)text.size())));range->Release();
 f.context->doc.selectionStart=first+(LONG)text.size();f.context->doc.selectionEnd=f.context->doc.selectionStart;
}
static void Arm(Fixture& f,bool undo=false){
 f.tip->_lastCfgCheck=GetTickCount64();BOOL eaten=TRUE;
 if(undo)f.tip->_shortcutKeys.Note(VK_CONTROL,true);
 assert(SUCCEEDED(f.tip->_OnTestKeyDownBody(f.context,undo?'Z':VK_BACK,0,&eaten)));
 assert(!eaten); // All original keys remain the application's responsibility.
 if(undo)f.tip->_shortcutKeys.Reset();
}
int wmain(){int cases=0;
 {Fixture f;BindSyntheticMemory(f);f.Candidate();assert(f.context->editSink&&f.tip->_autoRollbackRange);
  Arm(f);assert(f.tip->_autoRollbackIntent==1);HostReplace(f,1,2,L"");Notify(f,1,1);
  assert(f.context->doc.text==L"你"&&f.tip->_undoResult=="undone"&&!f.tip->_lastUndoToken);
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(0LL,0LL));++cases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate(false);assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(0LL,1LL));
  Arm(f);HostReplace(f,1,2,L"");Notify(f,1,1);assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(0LL,0LL));++cases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();Arm(f,true);assert(f.tip->_autoRollbackIntent==2);
  HostReplace(f,0,2,L"");Notify(f,0,0);assert(f.context->doc.text.empty()&&f.tip->_undoResult=="undone");
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(0LL,0LL));++cases;}
 {Fixture f;BindSyntheticMemory(f);f.context->doc.text=L"ni'hao";auto* composition=new Composition(f.tip,&f.context->doc);
  f.tip->_pComposition=composition;f.tip->_compositionContext=f.context;f.context->AddRef();f.Candidate();
  assert(f.tip->_autoRollbackRestoreKnown&&f.tip->_autoRollbackRestoreLength==6);Arm(f,true);
  HostReplace(f,0,2,L"ni'hao");Notify(f,0,6);assert(f.tip->_undoResult=="undone"&&f.context->doc.text==L"ni'hao");
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(0LL,0LL));++cases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();const int writes=f.context->doc.writes;Arm(f);Notify(f,2,2);
  assert(f.context->doc.writes==writes&&WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));++cases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();HostReplace(f,1,2,L"");Notify(f,1,1);
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));++cases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();Arm(f);HostReplace(f,1,2,L"错");Notify(f,1,2);
  assert(f.context->doc.text==L"你错"&&WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));++cases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();f.tip->_autoRollbackTick-=5001;Arm(f);assert(!f.context->editSink);
  HostReplace(f,1,2,L"");Notify(f,1,1);assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));++cases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();Arm(f);f.tip->_autoRollbackArmedTick-=1001;
  HostReplace(f,1,2,L"");Notify(f,1,1);assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));++cases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();f.context->doc.privateScope=true;const int reads=f.context->doc.reads;
  Arm(f);assert(!f.tip->_autoRollbackIntent);HostReplace(f,1,2,L"");Notify(f,1,1);
  assert(f.context->doc.reads==reads&&WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));++cases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();Arm(f);f.context->doc.privateScope=true;const int reads=f.context->doc.reads;
  HostReplace(f,1,2,L"");Notify(f,1,1);assert(!f.context->editSink&&f.context->doc.reads==reads);
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));++cases;}
 {Fixture f;BindSyntheticMemory(f);f.context->doc.transitory=true;f.Candidate();assert(!f.context->editSink);Arm(f);
  HostReplace(f,1,2,L"");Notify(f,1,1);assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));++cases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();Arm(f);f.context->doc.ownEdit=true;HostReplace(f,1,2,L"");Notify(f,1,1);
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));++cases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();Arm(f);HostReplace(f,1,2,L"");Notify(f,1,1,false);
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));++cases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();Arm(f);f.tip->OnSetFocus(FALSE);assert(!f.context->editSink);
  HostReplace(f,1,2,L"");Notify(f,1,1);assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(1LL,0LL));++cases;}
 {Fixture f;BindSyntheticMemory(f);f.Candidate();Arm(f);HostReplace(f,1,2,L"");Notify(f,1,1);Notify(f,1,1);
  assert(WordEvidence(f,"ni hao",L"你好")==std::make_pair(0LL,0LL));++cases;}
 printf("PASS %d verified document rollback cases; live gravity, no real editor, no swallowed keys\n",cases);
}
