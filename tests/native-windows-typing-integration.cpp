// Real Windows conversion wired through production TSF commits; synthetic COM
// document only. This is not a claim about Notepad/Word/browser interoperability.
#define wmain PreviousCommitTestMain
#include "native-commit-transactions.cpp"
#undef wmain
static unsigned integrationChecks=0;
static void CheckIntegration(bool value,const char* text){if(!value){printf("FAIL %s\n",text);abort();}++integrationChecks;printf("PASS %s\n",text);}
static size_t FindWord(const CTextService* tip,const wchar_t* text){for(size_t i=0;i<tip->_candsAll.size();++i)if(tip->_candsAll[i]==text)return i;return SIZE_MAX;}
int wmain(){
    {
        Fixture f;f.tip->_compose="shurufazhendehenhaoyong";f.tip->_UpdateCandidates();
        CheckIntegration(f.tip->_candsAll[0]==L"输入法真的很好用","production TIP uses Windows sentence result without loading tip_lex.dat");
        f.tip->_CommitGlobal(f.context,0,false);
        CheckIntegration(f.context->doc.text==L"输入法真的很好用"&&f.tip->_compose.empty()&&f.context->doc.writes==1,"Windows whole sentence commits once through guarded TSF transaction");
    }
    {
        Fixture f;f.tip->_compose="shurufazhendehenhaoyong";f.tip->_UpdateCandidates();
        const auto prefix=FindWord(f.tip,L"输入法");CheckIntegration(prefix<SIZE_MAX,"Windows prefix is present in production candidates");
        f.tip->_CommitGlobal(f.context,(int)prefix,true);
        CheckIntegration(f.context->doc.text==L"输入法"&&f.tip->_compose=="zhendehenhaoyong","prefix selection leaves exact unconsumed raw sentence");
        CheckIntegration(!f.tip->_candsAll.empty()&&f.tip->_candsAll[0]==L"真的很好用","unconsumed sentence is reconverted by Windows");
        f.tip->_CommitGlobal(f.context,0,false);
        CheckIntegration(f.context->doc.text==L"输入法真的很好用"&&f.tip->_compose.empty(),"two Windows fragments finish without duplication or loss");
        CheckIntegration(f.tip->_lexicon.LookupUserWords("shu ru fa zhen de hen hao yong")==std::vector<std::wstring>{L"输入法真的很好用"},"confirmed segmented phrase is retained as personal vocabulary");
    }
    {
        Fixture f;f.tip->_compose="ni'hao";f.tip->_UpdateCandidates();const auto first=FindWord(f.tip,L"你");
        CheckIntegration(first<SIZE_MAX,"Windows single-character prefix is available");
        f.tip->_CommitGlobal(f.context,(int)first,true);
        CheckIntegration(f.context->doc.text==L"你"&&f.tip->_compose=="'hao"&&f.tip->_candsAll[0]==L"好","explicit separator survives partial commit and does not break Windows conversion");
        f.tip->_CommitGlobal(f.context,0,false);CheckIntegration(f.context->doc.text==L"你好","separator is not leaked into final Chinese text");
    }
    {
        Fixture f;f.tip->_compose="woshizgr";f.tip->_UpdateCandidates();
        CheckIntegration(f.tip->_candsAll[0]==L"我是中国人","mixed spelling result reaches actual TIP candidate vector");
        f.tip->_HandleSmartPunctuation(f.context,'1',true);
        CheckIntegration(f.context->doc.text==L"我是中国人！"&&f.context->doc.writes==1,"Windows candidate and punctuation share a single document write");
    }
    {
        Fixture f;f.tip->_compose="nihao";f.tip->_UpdateCandidates();f.Anchor();f.context->delayAsync=true;
        f.tip->_OnCandidatePicked(0);CheckIntegration(f.context->queued&&!f.context->doc.writes,"mouse route defers Windows candidate until valid write cookie");
        f.context->Complete();CheckIntegration(f.context->doc.text==L"你好"&&f.context->doc.writes==1,"mouse-picked Windows candidate commits once");
    }
    {
        Fixture f;f.tip->_compose="nihao";f.tip->_UpdateCandidates();f.Anchor();f.context->delayAsync=true;
        f.tip->_OnCandidatePicked(0);++f.tip->_stateEpoch;f.tip->_compose="hao";
        CheckIntegration(f.context->Complete()==E_ABORT&&f.context->doc.text.empty()&&f.tip->_compose=="hao","stale mouse callback cannot commit newer Windows query input");
    }
    {
        Fixture f;f.tip->_compose=std::string(257,'n');f.tip->_UpdateCandidates();f.tip->_CommitGlobal(f.context,0,false);
        CheckIntegration(f.context->doc.text==std::wstring(257,L'n')&&f.tip->_compose.empty(),"provider length rejection preserves every raw byte for literal recovery");
    }
    CheckIntegration(!liveComObjects&&g_cRefDll==0,"all Windows workers and fake COM references are released");
    printf("PASS %u Windows-to-TSF integration checks\n",integrationChecks);return 0;
}
