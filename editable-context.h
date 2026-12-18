#pragma once
#include <windows.h>
#include <msctf.h>
#include <oleauto.h>
#include <initializer_list>
inline bool IMECompartmentSet(IUnknown* owner,REFGUID guid){
    if(!owner)return false;
    ITfCompartmentMgr* mgr=nullptr;ITfCompartment* compartment=nullptr;
    if(FAILED(owner->QueryInterface(IID_ITfCompartmentMgr,(void**)&mgr)))return false;
    VARIANT value;VariantInit(&value);bool set=false;
    if(SUCCEEDED(mgr->GetCompartment(guid,&compartment))&&compartment){
        if(SUCCEEDED(compartment->GetValue(&value)))set=(value.vt==VT_I4&&value.lVal!=0)||(value.vt==VT_BOOL&&value.boolVal!=VARIANT_FALSE);
        VariantClear(&value);compartment->Release();
    }
    mgr->Release();return set;
}
inline bool IMECanEdit(ITfContext* context,IUnknown* threadMgr=nullptr){
    if(!context)return false;
    TF_STATUS status={};
    // An unavailable status is not evidence of an editable document. Preserve
    // the app's native shortcut instead of consuming a key we cannot insert.
    if(FAILED(context->GetStatus(&status))||(status.dwDynamicFlags&TS_SD_READONLY))return false;
    for(auto owner:{static_cast<IUnknown*>(context),threadMgr})if(
        IMECompartmentSet(owner,GUID_COMPARTMENT_KEYBOARD_DISABLED)||
        IMECompartmentSet(owner,GUID_COMPARTMENT_EMPTYCONTEXT))return false;
    return true;
}
