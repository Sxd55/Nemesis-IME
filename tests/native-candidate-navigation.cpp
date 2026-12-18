// User contract: bare left/right move the selected candidate, not raw pinyin.
// Uses production TSF callbacks with synthetic documents and isolated storage.
#define wmain PreviousCommitTestMain
#include "native-commit-transactions.cpp"
#undef wmain
static int navigationTotal=0,navigationFailed=0;
static void NavigationCheck(bool ok,const char* name){++navigationTotal;if(!ok)++navigationFailed;printf("%s %s\n",ok?"PASS":"FAIL",name);}
static bool NavKey(Fixture& f,WPARAM key){BOOL eaten=FALSE;f.tip->OnKeyDown(f.context,key,0,&eaten);return eaten==TRUE;}
static void NavigationInput(Fixture& f){
    f.tip->_lastCfgCheck=GetTickCount64();f.tip->_compose="nihao";
    f.tip->_composeCursor=5;f.tip->_sel=0;f.tip->_page=0;
    f.tip->_candsAll={L"你好",L"拟好",L"三",L"四",L"五",L"六",L"七",L"泥号"};
    f.tip->_candPy.resize(8,"ni hao");f.tip->_candRemain.resize(8,"");
}
int wmain(){
    py::SetCandPerPage(7);py::SetCandLayoutDir(py::CandLayoutDir::Horizontal);
    {Fixture f;NavigationInput(f);NavigationCheck(NavKey(f,VK_RIGHT)&&f.tip->_sel==1&&f.tip->_page==0,"Right selects second candidate");NavigationCheck(f.tip->_compose=="nihao"&&f.tip->_ComposeCaret()==5&&!f.context->doc.writes,"candidate movement preserves raw input and document caret");}
    {Fixture f;NavigationInput(f);NavKey(f,VK_RIGHT);NavKey(f,VK_LEFT);NavigationCheck(f.tip->_sel==0&&f.tip->_page==0,"Left returns to first candidate");}
    {Fixture f;NavigationInput(f);NavKey(f,VK_LEFT);NavigationCheck(f.tip->_sel==0&&f.tip->_page==0&&f.tip->_ComposeCaret()==5,"Left at first candidate is clamped without moving pinyin caret");}
    {Fixture f;NavigationInput(f);for(int i=0;i<7;++i)NavKey(f,VK_RIGHT);NavigationCheck(f.tip->_page==1&&f.tip->_sel==0,"Right crosses from page end to next candidate");NavKey(f,VK_LEFT);NavigationCheck(f.tip->_page==0&&f.tip->_sel==6,"Left crosses to previous page final candidate");}
    {Fixture f;NavigationInput(f);for(int i=0;i<20;++i)NavKey(f,VK_RIGHT);NavigationCheck(f.tip->_page==1&&f.tip->_sel==0&&f.tip->_ComposeCaret()==5,"Right stops at final candidate");}
    {Fixture f;NavigationInput(f);NavKey(f,VK_HOME);NavKey(f,VK_RIGHT);NavigationCheck(f.tip->_sel==1&&f.tip->_ComposeCaret()==0,"candidate selection preserves an interior pinyin cursor");NavKey(f,VK_END);NavigationCheck(f.tip->_sel==1&&f.tip->_ComposeCaret()==5,"End restores pinyin cursor without resetting candidate selection");}
    {Fixture f;NavigationInput(f);NavKey(f,VK_DOWN);NavKey(f,VK_UP);NavigationCheck(f.tip->_sel==0&&f.tip->_ComposeCaret()==5,"existing up/down candidate navigation remains available");}
    {Fixture f;NavigationInput(f);py::SetCandLayoutDir(py::CandLayoutDir::Vertical);NavKey(f,VK_RIGHT);NavigationCheck(f.tip->_sel==1&&f.tip->_ComposeCaret()==5,"preset layout does not remove left/right selection");py::SetCandLayoutDir(py::CandLayoutDir::Horizontal);}
    {Fixture f;NavigationInput(f);f.tip->_candsAll.clear();NavigationCheck(NavKey(f,VK_LEFT)&&NavKey(f,VK_RIGHT)&&f.tip->_ComposeCaret()==5,"empty candidate list never moves or consumes raw characters");}
    {Fixture f;NavigationInput(f);BOOL right=FALSE,left=FALSE;f.tip->OnTestKeyDown(f.context,VK_RIGHT,0,&right);f.tip->OnTestKeyDown(f.context,VK_LEFT,0,&left);NavigationCheck(right&&left&&f.tip->_sel==0,"test callback claims arrows without mutating selection");}
    {Fixture f;f.tip->_lastCfgCheck=GetTickCount64();NavigationCheck(!NavKey(f,VK_LEFT)&&!NavKey(f,VK_RIGHT),"outside composition arrows remain native");}
    {Fixture f;NavigationInput(f);f.tip->_enMode=true;NavigationCheck(!NavKey(f,VK_RIGHT)&&f.tip->_sel==0,"English mode preserves application navigation");}
    {Fixture f;NavigationInput(f);f.tip->_shortcutKeys.Note(VK_CONTROL,true);NavigationCheck(!NavKey(f,VK_RIGHT)&&f.tip->_sel==0,"Ctrl plus Right is passed to application");f.tip->_shortcutKeys.Note(VK_CONTROL,false);}
    {Fixture f;NavigationInput(f);f.context->doc.readOnly=true;NavigationCheck(!NavKey(f,VK_RIGHT)&&f.tip->_compose.empty(),"readonly context keeps native arrows and discards stale composition");}
    {Fixture f;NavigationInput(f);f.context->delayAsync=true;f.Anchor();f.tip->_OnCandidatePicked(0);NavKey(f,VK_RIGHT);NavigationCheck(f.context->Complete()==E_ABORT&&!f.context->doc.writes&&f.tip->_sel==1,"arrow movement invalidates an older queued mouse commit");}
    {Fixture f;NavigationInput(f);BindSyntheticMemory(f);NavKey(f,VK_RIGHT);NavKey(f,VK_SPACE);NavigationCheck(f.context->doc.text==L"拟好"&&f.tip->_compose.empty()&&f.context->doc.writes==1,"Space commits arrow-selected candidate once");NavigationCheck(WordEvidence(f,"ni hao",L"拟好")==std::make_pair(1LL,0LL),"arrow-selected Space remains explicit learning evidence");}
    {Fixture f;NavigationInput(f);NavKey(f,VK_RIGHT);NavKey(f,'W');NavigationCheck(f.tip->_compose=="nihaow"&&f.tip->_sel==0,"typing after selection appends raw input and resets candidate focus");}
    NavigationCheck(!liveComObjects&&g_cRefDll==0,"all synthetic owners and module references released");
    printf("%d/%d candidate navigation checks passed\n",navigationTotal-navigationFailed,navigationTotal);return navigationFailed?1:0;
}
