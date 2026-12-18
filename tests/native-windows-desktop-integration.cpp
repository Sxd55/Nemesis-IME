// Actual Windows conversion plus production TSF transactions in an isolated
// synthetic COM document. No desktop activation, application keys or real data.
#define wmain PreviousCommitTestMain
#include "native-commit-transactions.cpp"
#undef wmain
static unsigned desktopChecks=0;
static void Verify(bool ok,const char* text){if(!ok){printf("FAIL %s\n",text);abort();}++desktopChecks;printf("PASS %s\n",text);}
static size_t Find(const CTextService* tip,const wchar_t* word){for(size_t i=0;i<tip->_candsAll.size();++i)if(tip->_candsAll[i]==word)return i;return SIZE_MAX;}
int wmain(){
    {
        Fixture f;f.tip->_compose="feiduichengjiami";f.tip->_UpdateCandidates();
        Verify(f.tip->_candsAll[0]==L"非对称加密"&&f.tip->_candPy[0]=="fei dui chen jia mi","native annotated conversion supplies clean text and canonical pronunciation");
        f.tip->_CommitGlobal(f.context,0,false);
        Verify(f.context->doc.text==L"非对称加密"&&f.context->doc.writes==1&&f.tip->_compose.empty(),"native correction commits exactly once without annotation or leftover letters");
    }
    {
        Fixture f;f.tip->_compose="lingzhishizhengming";f.tip->_UpdateCandidates();const auto at=Find(f.tip,L"零知识证明");
        Verify(at==1,"native second candidate survives the conversion adapter");
        f.tip->_CommitGlobal(f.context,(int)at,true);
        Verify(f.context->doc.text==L"零知识证明"&&f.tip->_compose.empty(),"explicit native choice commits complete composition");
        f.tip->_compose="lingzhishizhengming";f.tip->_UpdateCandidates();
        Verify(f.tip->_candsAll[0]==L"零知识证明","explicit local choice immediately promotes the recovered native candidate");
    }
    {
        Fixture f;f.tip->_compose="bksy";f.tip->_UpdateCandidates();const auto at=Find(f.tip,L"不可思议的");
        Verify(at<SIZE_MAX&&f.tip->_candPy[at]=="bu ke si yi de"&&f.tip->_candRemain[at].empty(),"OS completion has more syllables than the abbreviation it consumes");
        f.tip->_CommitGlobal(f.context,(int)at,true);
        Verify(f.context->doc.text==L"不可思议的"&&f.tip->_compose.empty()&&f.context->doc.writes==1,"native abbreviation completion commits without missing or repeated input");
    }
    {
        Fixture f;f.tip->_compose="qing'deng'wo'chong'xin'deng'lu";f.tip->_UpdateCandidates();const auto at=Find(f.tip,L"请等");
        Verify(at<SIZE_MAX&&f.tip->_candRemain[at]=="'wo'chong'xin'deng'lu","native prefix retains the exact remaining separator and typing");
        f.tip->_CommitGlobal(f.context,(int)at,true);
        Verify(f.context->doc.text==L"请等"&&f.tip->_compose=="'wo'chong'xin'deng'lu","partial native selection does not swallow the next segment");
        f.tip->_CommitGlobal(f.context,0,false);
        Verify(f.context->doc.text==L"请等我重新登陆"&&f.tip->_compose.empty(),"native remainder reconverts and finishes without punctuation leakage");
    }
    {
        Fixture f;f.tip->_compose="feiduichengjiami";f.tip->_UpdateCandidates();f.Anchor();f.context->delayAsync=true;
        f.tip->_OnCandidatePicked(0);Verify(f.context->queued&&f.context->doc.writes==0,"mouse native candidate waits for TSF write permission");
        f.context->Complete();Verify(f.context->doc.text==L"非对称加密"&&f.context->doc.writes==1,"mouse native conversion commits once after asynchronous edit session");
    }
    {
        Fixture f;f.tip->_compose="feiduichengjiami";f.tip->_UpdateCandidates();f.Anchor();f.context->delayAsync=true;
        f.tip->_OnCandidatePicked(0);++f.tip->_stateEpoch;f.tip->_compose="hao";
        Verify(f.context->Complete()==E_ABORT&&f.context->doc.text.empty()&&f.tip->_compose=="hao","stale native choice cannot write after focus or composition changes");
    }
    Verify(!liveComObjects&&g_cRefDll==0,"native conversion workers and controlled COM objects are released");
    printf("PASS %u native desktop TSF integration checks\n",desktopChecks);return 0;
}
