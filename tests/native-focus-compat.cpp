// Production key callbacks with synthetic TSF focus; no installed host/user data.
#define wmain PreviousCommitTestMain
#include "native-commit-transactions.cpp"
#undef wmain
static int total=0,failed=0;
static void Check(bool passed,const char* name){++total;if(!passed)++failed;printf("%s %s\n",passed?"PASS":"FAIL",name);}
static void OldCandidate(Fixture& f){f.tip->_lastCfgCheck=GetTickCount64();f.tip->_compose="nihao";f.tip->_candsAll={L"你好"};f.tip->_candPy={"ni hao"};f.tip->_candRemain={""};f.Anchor();}
int wmain(){
 {Fixture f;f.tip->_lastCfgCheck=GetTickCount64();BOOL eaten=FALSE;f.tip->OnTestKeyDown(f.context,'A',0,&eaten);Check(eaten,"focused editable alpha remains captured");}
 {Fixture f;auto* other=new Context;f.manager->doc->context=other;BOOL eaten=TRUE;f.tip->_lastCfgCheck=GetTickCount64();f.tip->OnTestKeyDown(f.context,'A',0,&eaten);Check(!eaten,"stale context test callback passes alpha");other->Release();}
 {Fixture f;auto* other=new Context;f.manager->doc->context=other;BOOL eaten=TRUE;f.tip->_lastCfgCheck=GetTickCount64();f.tip->OnKeyDown(f.context,'A',0,&eaten);Check(!eaten&&f.tip->_compose.empty()&&!f.context->doc.writes,"stale context actual callback passes alpha without compose");other->Release();}
 {Fixture f;f.context->doc.failStatus=true;BOOL eaten=TRUE;f.tip->_lastCfgCheck=GetTickCount64();f.tip->OnTestKeyDown(f.context,'D',0,&eaten);Check(!eaten,"failed status test callback preserves native shortcut");}
 {Fixture f;f.context->doc.failStatus=true;BOOL eaten=TRUE;f.tip->_lastCfgCheck=GetTickCount64();f.tip->OnKeyDown(f.context,'D',0,&eaten);Check(!eaten&&f.tip->_compose.empty()&&!f.context->doc.writes,"failed status actual callback preserves native shortcut");}
 {Fixture f;f.context->doc.readOnly=true;BOOL eaten=TRUE;f.tip->OnTestKeyDown(f.context,'A',0,&eaten);Check(!eaten,"readonly passes native alpha");}
 {Fixture f;OldCandidate(f);auto* other=new Context;f.manager->doc->context=other;BOOL eaten=TRUE;f.tip->OnKeyDown(other,VK_SPACE,0,&eaten);Check(!eaten&&f.tip->_compose.empty()&&!other->doc.writes&&!f.context->doc.writes,"rejected inline composition cannot migrate on Space");other->Release();}
 {Fixture f;OldCandidate(f);auto* other=new Context;f.manager->doc->context=other;BOOL eaten=TRUE;f.tip->OnTestKeyDown(other,VK_SPACE,0,&eaten);Check(!eaten&&f.tip->_compose.empty(),"test callback discards old input before key classification");other->Release();}
 {Fixture f;OldCandidate(f);f.context->doc.readOnly=true;BOOL eaten=TRUE;f.tip->OnTestKeyDown(f.context,'A',0,&eaten);Check(!eaten&&f.tip->_compose.empty()&&!f.tip->_shownContext,"losing editability cancels stale pending input state");}
 {Fixture f;OldCandidate(f);auto* other=new Context;f.manager->doc->context=other;f.tip->_OnCandidatePicked(0);Check(!other->doc.writes&&!f.context->doc.writes,"mouse candidate rejected after focus changes");other->Release();}
 {Fixture f;f.context->delayAsync=true;f.Candidate(true,true);f.context->doc.readOnly=true;BOOL eaten=TRUE;f.tip->OnTestKeyDown(f.context,'A',0,&eaten);const auto hr=f.context->Complete();Check(!eaten&&hr==E_ABORT&&!f.context->doc.writes&&f.tip->_compose.empty(),"editability loss invalidates queued mouse commit");}
 {Fixture f;auto* edit=new CCompositionSession(f.tip,f.context,CSA_COMMIT,L"synthetic");auto* other=new Context;f.manager->doc->context=other;const auto hr=edit->DoEditSession(1);Check(hr==E_ABORT&&!edit->TextWritten()&&!f.context->doc.writes,"inline commit rechecks focus under edit cookie");edit->Release();other->Release();}
 {Fixture f;auto* edit=new CCompositionSession(f.tip,f.context,CSA_COMMIT,L"synthetic");f.context->doc.readOnly=true;const auto hr=edit->DoEditSession(1);Check(hr==E_ABORT&&!edit->TextWritten()&&!f.context->doc.writes,"inline commit rechecks readonly under edit cookie");edit->Release();}
 {Fixture f;auto* edit=new CCompositionSession(f.tip,f.context,CSA_COMMIT,L"synthetic");++f.tip->_stateEpoch;const auto hr=edit->DoEditSession(1);Check(hr==E_ABORT&&!edit->TextWritten()&&!f.context->doc.writes,"superseded inline commit rejects stale state epoch");edit->Release();}
 {Fixture f;OldCandidate(f);auto* stale=new Context;BOOL eaten=TRUE;f.tip->OnTestKeyDown(stale,'A',0,&eaten);Check(!eaten&&f.tip->_compose=="nihao"&&f.tip->_shownContext==f.context,"late foreign callback preserves current editor input");stale->Release();}
 printf("%d/%d focus compatibility checks passed\n",total-failed,total);return failed?1:0;
}
