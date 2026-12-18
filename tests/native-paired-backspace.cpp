// Frozen behavior assertions through real production TSF callbacks. Synthetic
// COM documents only; no installed IPC, user documents, or personal tables.
#define wmain PreviousCommitTestMain
#include "native-commit-transactions.cpp"
#undef wmain
static unsigned total=0,failed=0;
static void CheckPair(bool ok,const char* text){++total;if(!ok)++failed;printf("%s %s\n",ok?"PASS":"FAIL",text);}
static void PairInput(Fixture& f,const std::wstring& text,LONG at,LONG end=-1){
 f.tip->_lastCfgCheck=GetTickCount64();f.context->doc.text=text;f.context->doc.selectionStart=at;f.context->doc.selectionEnd=end<0?at:end;
}
static bool PairKey(Fixture& f,bool test=false){BOOL eaten=FALSE;if(test)f.tip->OnTestKeyDown(f.context,VK_BACK,0,&eaten);else f.tip->OnKeyDown(f.context,VK_BACK,0,&eaten);return eaten==TRUE;}
int wmain(){
 for(const auto& pair:{L"（）",L"【】",L"《》",L"‘’",L"“”"}){
  {Fixture f;PairInput(f,pair,1);CheckPair(PairKey(f)&&f.context->doc.text.empty()&&f.context->doc.writes==1&&f.context->doc.selectionStart==0,"bare Backspace removes an empty matching pair in one edit");}
  {Fixture f;PairInput(f,pair,1);CheckPair(PairKey(f,true)&&!f.context->doc.writes&&f.context->doc.text==pair,"test callback claims only a verified pair without modifying text");CheckPair(PairKey(f)&&f.context->doc.text.empty()&&f.context->doc.writes==1,"test plus real callback does not delete twice");}
 }
 {Fixture f;PairInput(f,L"甲（【】）乙",3);f.context->doc.formatting={11,12,13,14,15,16};CheckPair(PairKey(f)&&f.context->doc.text==L"甲（）乙"&&f.context->doc.formatting==std::vector<int>({11,12,15,16})&&f.context->doc.selectionStart==2,"nested deletion preserves surrounding rich-text properties");CheckPair(PairKey(f)&&f.context->doc.text==L"甲乙"&&f.context->doc.formatting==std::vector<int>({11,16}),"second Backspace removes the now-empty outer pair");}
 for(const auto& text:{L"（甲）",L"（】",L"😀",L"甲乙",L"()",L"“ ”"}){
  Fixture f;PairInput(f,text,1);CheckPair(!PairKey(f,true)&&!PairKey(f)&&!f.context->doc.writes&&f.context->doc.text==text,"content, mismatch, emoji, ASCII and spaces preserve native Backspace");
 }
 {Fixture f;PairInput(f,L"（）",0);CheckPair(!PairKey(f,true)&&!PairKey(f)&&!f.context->doc.writes,"document start does not invent a preceding bracket");}
 {Fixture f;PairInput(f,L"（）",2);CheckPair(!PairKey(f,true)&&!PairKey(f)&&!f.context->doc.writes,"caret after the pair preserves ordinary native deletion");}
 {Fixture f;PairInput(f,L"（）",0,2);CheckPair(!PairKey(f,true)&&!PairKey(f)&&!f.context->doc.writes,"noncollapsed selection is left for the application");}
 {Fixture f;PairInput(f,L"（）",1);f.tip->_smartPunct=false;CheckPair(!PairKey(f,true)&&!PairKey(f)&&!f.context->doc.reads,"disabled smart punctuation does not inspect text");}
 {Fixture f;PairInput(f,L"（）",1);f.tip->_enMode=true;CheckPair(!PairKey(f,true)&&!PairKey(f)&&!f.context->doc.reads,"English mode preserves native Backspace");}
 {Fixture f;PairInput(f,L"（）",1);f.tip->_shortcutKeys.Note(VK_CONTROL,true);CheckPair(!PairKey(f,true)&&!PairKey(f)&&!f.context->doc.reads,"Ctrl plus Backspace preserves word deletion");f.tip->_shortcutKeys.Reset();}
 {Fixture f;PairInput(f,L"（）",1);CommitTestShiftDown=true;CheckPair(!PairKey(f,true)&&!PairKey(f)&&!f.context->doc.reads,"Shift plus Backspace preserves application behavior");CommitTestShiftDown=false;}
 {Fixture f;PairInput(f,L"（）",1);f.context->doc.privateScope=true;CheckPair(!PairKey(f,true)&&!PairKey(f)&&!f.context->doc.reads&&!f.context->doc.writes,"sensitive scope is rejected before reading neighboring text");}
 {Fixture f;PairInput(f,L"（）",1);f.context->doc.failScope=true;CheckPair(!PairKey(f,true)&&!PairKey(f)&&!f.context->doc.reads&&!f.context->doc.writes,"unavailable scope falls back without text access");}
 {Fixture f;PairInput(f,L"（）",1);f.context->doc.readOnly=true;CheckPair(!PairKey(f,true)&&!PairKey(f)&&!f.context->doc.reads,"readonly context preserves native handling");}
 {Fixture f;PairInput(f,L"（）",1);f.manager->doc->context=nullptr;CheckPair(!PairKey(f,true)&&!PairKey(f)&&!f.context->doc.reads,"unfocused context cannot read or delete a pair");}
 {Fixture f;PairInput(f,L"（）",1);f.context->refuseSync=true;CheckPair(!PairKey(f,true)&&!PairKey(f)&&!f.context->doc.writes,"refused synchronous lock never swallows Backspace");}
 {Fixture f;PairInput(f,L"（）",1);f.context->doc.failRead=true;CheckPair(!PairKey(f,true)&&!PairKey(f)&&!f.context->doc.writes,"failed neighbor read preserves native handling");}
 {Fixture f;PairInput(f,L"（）",1);f.context->doc.shortShift=true;CheckPair(!PairKey(f,true)&&!PairKey(f)&&!f.context->doc.writes,"short range movement cannot erase an uncertain pair");}
 {Fixture f;PairInput(f,L"（）",1);CheckPair(PairKey(f,true),"matching pair is initially eligible");f.context->doc.failWrite=true;CheckPair(!PairKey(f)&&f.context->doc.text==L"（）"&&!f.context->doc.writes,"failed SetText is not claimed as a successful deletion");}
 {Fixture f;PairInput(f,L"甲（）乙",2);f.context->doc.failCaret=true;CheckPair(PairKey(f)&&f.context->doc.text==L"甲乙"&&f.context->doc.writes==1,"caret failure after successful deletion cannot replay native Backspace");}
 {Fixture f;PairInput(f,L"（）",1);CheckPair(PairKey(f,true),"test callback recognizes original matching symbols");f.context->doc.text=L"（甲";CheckPair(!PairKey(f)&&!f.context->doc.writes,"real callback revalidates text changed after test callback");}
 {Fixture f;PairInput(f,L"（）",1);f.tip->_compose="ni";f.tip->_composeCursor=2;PairKey(f);CheckPair(f.tip->_compose=="n"&&f.context->doc.text==L"（）","active pinyin keeps raw-character Backspace editing");}
 {Fixture f;PairInput(f,L"（）",1);BindSyntheticMemory(f);PairKey(f);CheckPair(!f.tip->_lexicon.PendingUserWords()&&!f.tip->_engine.PendingLearn(),"punctuation deletion creates no learning event");}
 CheckPair(!liveComObjects&&g_cRefDll==0,"all edit sessions and synthetic COM owners are released");
 printf("%u/%u paired Backspace checks passed\n",total-failed,total);return failed?1:0;
}
