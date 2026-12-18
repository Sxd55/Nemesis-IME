#pragma once
#include <msctf.h>
#include "PunctMap.h"
#include <string>
#include <vector>

namespace imepunct {
struct Range {
    ITfRange* value=nullptr;
    ~Range(){if(value)value->Release();}
    ITfRange** Out(){return &value;}
    ITfRange* operator->()const{return value;}
};
struct Result {
    HRESULT hr=E_FAIL;
    bool written=false, caretMoved=false;
    bool protectedSelection=false, rolledBack=false, partial=false;
};
inline HRESULT ReadAll(ITfRange* range,TfEditCookie ec,size_t limit,std::wstring& output) {
    Range cursor;if(FAILED(range->Clone(cursor.Out()))||!cursor.value)return E_FAIL;
    std::vector<wchar_t> text(limit+1);ULONG count=0;
    HRESULT hr=cursor->GetText(ec,TF_TF_MOVESTART,text.data(),(ULONG)text.size(),&count);
    if(FAILED(hr)||count>limit)return FAILED(hr)?hr:E_FAIL;
    LONG remaining=1;hr=cursor->CompareStart(ec,range,TF_ANCHOR_END,&remaining);
    if(FAILED(hr)||remaining!=0)return E_FAIL; // Never replace a truncated selection.
    output.assign(text.data(),count);return S_OK;
}
inline bool ReadNeighbors(ITfRange* target,TfEditCookie ec,wchar_t& next,std::wstring& left) {
    Range right,before;
    if(FAILED(target->Clone(right.Out()))||!right.value||FAILED(right->Collapse(ec,TF_ANCHOR_END)))return false;
    ULONG count=0;wchar_t character=0;
    if(FAILED(right->GetText(ec,TF_TF_IGNOREEND,&character,1,&count)))return false;
    next=count?character:0;
    if(FAILED(target->Clone(before.Out()))||!before.value||FAILED(before->Collapse(ec,TF_ANCHOR_START)))return false;
    LONG shifted=0;if(FAILED(before->ShiftStart(ec,-256,&shifted,nullptr))||shifted>0||shifted<-256)return false;
    return SUCCEEDED(ReadAll(before.value,ec,256,left));
}
inline bool Unclosed(const std::wstring& left,wchar_t open,wchar_t close) {
    int balance=0;
    for(wchar_t c:left){if(c==L'\r'||c==L'\n')balance=0;else if(c==open)++balance;else if(c==close&&balance>0)--balance;}
    return balance>0;
}
inline HRESULT MoveCaret(ITfContext* context,ITfRange* written,TfEditCookie ec,LONG offset,bool& moved) {
    Range caret;HRESULT hr=written->Clone(caret.Out());if(FAILED(hr)||!caret.value)return E_FAIL;
    if(FAILED(hr=caret->Collapse(ec,TF_ANCHOR_END)))return hr;
    if(offset){LONG actual=0;hr=caret->ShiftStart(ec,offset,&actual,nullptr);
        if(FAILED(hr)||actual!=offset)return FAILED(hr)?hr:E_FAIL;
        if(FAILED(hr=caret->Collapse(ec,TF_ANCHOR_START)))return hr;
    }
    TF_SELECTION selection{caret.value,{TF_AE_NONE,FALSE}};
    hr=context->SetSelection(ec,1,&selection);moved=SUCCEEDED(hr);return hr;
}
// Inspect exactly two adjacent BMP punctuation symbols. Never expand across
// selected content or delete text merely because an opening symbol is nearby.
inline HRESULT EmptyPairRange(ITfRange* caret,TfEditCookie ec,Range& pair) {
    BOOL empty=FALSE;HRESULT hr=caret->IsEmpty(ec,&empty);
    if(FAILED(hr)||!empty)return FAILED(hr)?hr:S_FALSE;
    if(FAILED(hr=caret->Clone(pair.Out()))||!pair.value)return FAILED(hr)?hr:E_FAIL;
    LONG shifted=0;
    if(FAILED(hr=pair->ShiftStart(ec,-1,&shifted,nullptr))||shifted!=-1)return FAILED(hr)?hr:S_FALSE;
    if(FAILED(hr=pair->ShiftEnd(ec,1,&shifted,nullptr))||shifted!=1)return FAILED(hr)?hr:S_FALSE;
    wchar_t symbols[2]{};ULONG count=0;
    if(FAILED(hr=pair->GetText(ec,0,symbols,2,&count)))return hr;
    if(count!=2)return S_FALSE;
    const wchar_t* pairs=L"（）【】《》‘’“”";
    for(size_t i=0;pairs[i];i+=2)if(symbols[0]==pairs[i]&&symbols[1]==pairs[i+1])return S_OK;
    return S_FALSE;
}
// Sensitive scopes may still commit, but must never inspect neighboring text.
inline void ApplyLiteral(ITfContext* context,ITfRange* target,TfEditCookie ec,
                         const std::wstring& text,Result& result) {
    result.hr=target->SetText(ec,0,text.data(),(LONG)text.size());
    if(FAILED(result.hr))return;
    result.written=true;
    result.hr=MoveCaret(context,target,ec,0,result.caretMoved);
}
// Insert only at the two collapsed boundaries. Replacing selected plain text
// would destroy its original properties, links and embedded objects.
inline Result& WrapSelection(ITfContext* context,ITfRange* selected,TfEditCookie ec,
                             wchar_t open,wchar_t close,Result& result) {
    result.protectedSelection=true;
    Range content,opening,closing;
    HRESULT hr=selected->Clone(content.Out());
    if(FAILED(hr)||!content.value){result.hr=FAILED(hr)?hr:E_FAIL;return result;}
    if(FAILED(hr=content->SetGravity(ec,TF_GRAVITY_FORWARD,TF_GRAVITY_BACKWARD))||
       FAILED(hr=content->Clone(opening.Out()))||!opening.value||
       FAILED(hr=content->Clone(closing.Out()))||!closing.value||
       FAILED(hr=opening->Collapse(ec,TF_ANCHOR_START))||
       FAILED(hr=closing->Collapse(ec,TF_ANCHOR_END))||
       FAILED(hr=opening->SetGravity(ec,TF_GRAVITY_BACKWARD,TF_GRAVITY_FORWARD))||
       FAILED(hr=closing->SetGravity(ec,TF_GRAVITY_BACKWARD,TF_GRAVITY_FORWARD))) {
        result.hr=FAILED(hr)?hr:E_FAIL;return result;
    }
    // Close first so a failed opening can retract exactly our own closing range.
    result.hr=closing->SetText(ec,0,&close,1);
    if(FAILED(result.hr))return result;
    result.written=true;
    const HRESULT openingHr=opening->SetText(ec,0,&open,1);
    if(FAILED(openingHr)) {
        const HRESULT rollbackHr=closing->SetText(ec,0,L"",0);
        result.rolledBack=SUCCEEDED(rollbackHr);
        result.partial=FAILED(rollbackHr);
        result.written=!result.rolledBack;
        result.hr=openingHr;
        if(result.rolledBack) {
            TF_SELECTION restore{content.value,{TF_AE_END,FALSE}};
            context->SetSelection(ec,1,&restore);
        }
        return result;
    }
    // The original content range excludes both inserted symbols by gravity.
    result.hr=MoveCaret(context,content.value,ec,0,result.caretMoved);
    return result;
}
// All reads and mutation occur under the caller's single write edit cookie.
// prefix is an already-resolved complete candidate; selection text is never
// interpreted as document history and is not retained after this call.
inline Result Apply(ITfContext* context,ITfRange* target,TfEditCookie ec,WPARAM key,bool shift,
                    bool smart,const std::wstring& prefix=L"",bool wrapSelection=true,Result* progress=nullptr) {
    Result local;Result& result=progress?*progress:local;if(!context||!target||!py::IsCnPunctVk(key,shift))return result;
    std::wstring left;wchar_t next=0;BOOL selectionEmpty=TRUE;
    if(wrapSelection&&FAILED(result.hr=target->IsEmpty(ec,&selectionEmpty)))return result;
    if(!ReadNeighbors(target,ec,next,left)){result.hr=E_FAIL;return result;}
    bool single=Unclosed(left,L'‘',L'’'),twice=Unclosed(left,L'“',L'”');
    const auto mapped=py::GetSmartPunct(key,shift,smart,&twice,&single);
    if(!mapped.text){result.hr=S_FALSE;return result;}
    std::wstring punctuation=mapped.text;LONG offset=mapped.cursorOffset;
    const bool quote=key==VK_OEM_7;
    const bool pair=punctuation.size()==2&&offset==-1;
    const bool closingKey=quote||(!shift&&key==VK_OEM_6)||(shift&&(key=='0'||key==VK_OEM_PERIOD));
    const wchar_t closing=pair?punctuation.back():punctuation.front();
    const bool skip=smart&&selectionEmpty&&closingKey&&next==closing;
    if(smart&&pair&&!selectionEmpty&&prefix.empty())
        return WrapSelection(context,target,ec,punctuation.front(),punctuation.back(),result);
    std::wstring replacement;
    if(skip){replacement=prefix;offset=1;}
    else if(smart&&quote&&(shift?Unclosed(left,L'“',L'”'):Unclosed(left,L'‘',L'’'))){replacement=prefix+closing;offset=0;}
    else replacement=prefix+punctuation;
    if(!skip||!prefix.empty()) {
        result.hr=target->SetText(ec,0,replacement.data(),(LONG)replacement.size());
        if(FAILED(result.hr))return result;
        result.written=true; // Any later failure must never replay this replacement.
    }
    result.hr=MoveCaret(context,target,ec,offset,result.caretMoved);return result;
}
}
