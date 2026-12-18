@echo off
setlocal
cd /d "%~dp0"
if not exist artifacts\release mkdir artifacts\release
if not exist artifacts\release\x86 mkdir artifacts\release\x86

setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
rc /nologo /fo artifacts\release\mnemosyne-brand.res mnemosyne-brand.rc
if errorlevel 1 exit /b 1
rc /nologo /fo artifacts\release\windows-engine-notice.res windows-engine-notice.rc
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE MMfreeWebUI.cpp /I"webview2_sdk\build\native\include" /Fe:MMfreeWebUI.exe /link artifacts\release\mnemosyne-brand.res user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib dwmapi.lib crypt32.lib "webview2_sdk\build\native\x64\WebView2LoaderStatic.lib" version.lib
if errorlevel 1 exit /b 1
pushd artifacts\release
cl /nologo /std:c++17 /LD /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX ..\..\TextService.cpp ..\..\DllMain.cpp ..\..\Register.cpp ..\..\WindowsPinyin.cpp ..\..\PinyinEngine.cpp ..\..\Lexicon.cpp ..\..\CandidateWindow.cpp ..\..\CscLog.cpp ..\..\LicenseCheck.cpp /link mnemosyne-brand.res windows-engine-notice.res /DEF:..\..\tip.def /OUT:tip_x64.dll kernel32.lib user32.lib gdi32.lib advapi32.lib ole32.lib oleaut32.lib shell32.lib uuid.lib bcrypt.lib iphlpapi.lib gdiplus.lib crypt32.lib runtimeobject.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE ..\..\MMfreeSetup.cpp /Fe:MMfreeSetup.exe /link mnemosyne-brand.res user32.lib gdi32.lib gdiplus.lib shell32.lib ole32.lib advapi32.lib comctl32.lib dwmapi.lib bcrypt.lib iphlpapi.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE ..\..\tip_enable.cpp /Fe:tip_enable.exe /link ole32.lib uuid.lib
if errorlevel 1 exit /b 1
copy /y ..\..\MMfreeWebUI.exe MMfreeWebUI.exe >nul
copy /y ..\..\cand_web.html cand_web.html >nul
copy /y ..\..\tip_lex.dat tip_lex.dat >nul
copy /y ..\..\tip_lex_ref10k.tsv tip_lex_ref10k.tsv >nul
copy /y ..\..\setup.ps1 setup.ps1 >nul
popd
cl /nologo /O2 /EHsc /W3 /std:c++17 /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX uninstaller.cpp /Fe:artifacts\release\Uninstall.exe /link artifacts\release\mnemosyne-brand.res user32.lib gdi32.lib gdiplus.lib ole32.lib shell32.lib advapi32.lib dwmapi.lib userenv.lib uuid.lib /SUBSYSTEM:WINDOWS
if errorlevel 1 exit /b 1
cl /nologo /O2 /EHsc /W3 /std:c++17 /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX installer-stub.cpp /Fe:artifacts\release\installer-stub.exe /link artifacts\release\mnemosyne-brand.res user32.lib gdi32.lib gdiplus.lib ole32.lib shell32.lib advapi32.lib dwmapi.lib userenv.lib comctl32.lib uuid.lib /SUBSYSTEM:WINDOWS
if errorlevel 1 exit /b 1
endlocal

rem 在独立 setlocal 环境中编译 32 位 tip_x86.dll，防止 x64/x86 工具链环境变量混用
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsamd64_x86.bat" >nul
if errorlevel 1 exit /b 1
rc /nologo /fo artifacts\release\x86\mnemosyne-brand.res mnemosyne-brand.rc
if errorlevel 1 exit /b 1
rc /nologo /fo artifacts\release\x86\windows-engine-notice.res windows-engine-notice.rc
if errorlevel 1 exit /b 1
pushd artifacts\release\x86
cl /nologo /std:c++17 /LD /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX ..\..\..\TextService.cpp ..\..\..\DllMain.cpp ..\..\..\Register.cpp ..\..\..\WindowsPinyin.cpp ..\..\..\PinyinEngine.cpp ..\..\..\Lexicon.cpp ..\..\..\CandidateWindow.cpp ..\..\..\CscLog.cpp ..\..\..\LicenseCheck.cpp /link mnemosyne-brand.res windows-engine-notice.res /DEF:..\..\..\tip_x86.def /OUT:..\tip_x86.dll kernel32.lib user32.lib gdi32.lib advapi32.lib ole32.lib oleaut32.lib shell32.lib uuid.lib bcrypt.lib iphlpapi.lib gdiplus.lib crypt32.lib runtimeobject.lib
if errorlevel 1 exit /b 1
popd
endlocal

echo UI release built in artifacts\release (x64 + x86)
exit /b 0
