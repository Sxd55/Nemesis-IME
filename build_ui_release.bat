@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\release mkdir artifacts\release
pushd artifacts\release
cl /nologo /LD /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE ..\..\TextService.cpp ..\..\DllMain.cpp ..\..\Register.cpp ..\..\PinyinEngine.cpp ..\..\Lexicon.cpp ..\..\CandidateWindow.cpp ..\..\CscLog.cpp ..\..\LicenseCheck.cpp /link /DEF:..\..\tip.def /OUT:tip_x64.dll ole32.lib oleaut32.lib advapi32.lib user32.lib gdi32.lib uuid.lib bcrypt.lib iphlpapi.lib shell32.lib gdiplus.lib
if errorlevel 1 exit /b 1
cl /nologo /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE ..\..\MMfreeSetup.cpp /Fe:MMfreeSetup.exe /link user32.lib gdi32.lib gdiplus.lib shell32.lib ole32.lib advapi32.lib comctl32.lib dwmapi.lib bcrypt.lib iphlpapi.lib
if errorlevel 1 exit /b 1
copy /y ..\..\cand_web.html cand_web.html >nul
popd
echo UI release built in artifacts\release
exit /b 0
