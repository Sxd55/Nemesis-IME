#include <windows.h>
#include <msctf.h>
#include <cstdio>
#include <cassert>
#include <initializer_list>
using FactoryFn=HRESULT(STDAPICALLTYPE*)(REFCLSID,REFIID,void**);
static LONG WINAPI sentinel(EXCEPTION_POINTERS*){return EXCEPTION_CONTINUE_SEARCH;}
static void handledFault(){__try{RaiseException(EXCEPTION_ACCESS_VIOLATION,0,0,nullptr);}__except(EXCEPTION_EXECUTE_HANDLER){}}
int wmain(int argc,wchar_t**argv){if(argc<3)return 2;CLSID id;assert(SUCCEEDED(CLSIDFromString(argv[2],&id)));CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);SetUnhandledExceptionFilter(sentinel);for(int i=0;i<30;i++){HMODULE m=LoadLibraryW(argv[1]);assert(m);auto get=(FactoryFn)GetProcAddress(m,"DllGetClassObject");IClassFactory* factory=nullptr;assert(SUCCEEDED(get(id,IID_IClassFactory,(void**)&factory)));ITfKeyEventSink* keys=nullptr;assert(SUCCEEDED(factory->CreateInstance(nullptr,IID_ITfKeyEventSink,(void**)&keys)));for(bool direct:{false,true})for(WPARAM mod:{WPARAM(VK_CONTROL),WPARAM(VK_MENU),WPARAM(VK_LWIN)}){BOOL eaten=TRUE;if(direct)keys->OnKeyDown(nullptr,mod,0,&eaten);else keys->OnTestKeyDown(nullptr,mod,0,&eaten);assert(!eaten);for(WPARAM key:{WPARAM('K'),WPARAM('A'),WPARAM('V'),WPARAM(VK_SPACE)}){eaten=TRUE;auto context=reinterpret_cast<ITfContext*>(1);if(direct)keys->OnKeyDown(context,key,0,&eaten);else keys->OnTestKeyDown(context,key,0,&eaten);assert(!eaten);}keys->OnTestKeyUp(nullptr,mod,0,&eaten);keys->OnKeyUp(nullptr,mod,0,&eaten);}keys->Release();factory->Release();FreeLibrary(m);auto previous=SetUnhandledExceptionFilter(sentinel);assert(previous==sentinel);handledFault();}puts("PASS 30 DLL load/unload cycles, real TSF modifier callbacks, host exception filter preserved");CoUninitialize();}
