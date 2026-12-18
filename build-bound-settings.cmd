@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\release mkdir artifacts\release
rc /nologo /fo artifacts\release\mnemosyne-brand.res mnemosyne-brand.rc
if errorlevel 1 exit /b 1
pushd artifacts\release
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE ..\..\MMfreeSetup.cpp /Fe:MMfreeSetup.exe /link mnemosyne-brand.res user32.lib gdi32.lib gdiplus.lib shell32.lib ole32.lib advapi32.lib comctl32.lib dwmapi.lib bcrypt.lib iphlpapi.lib
exit /b %errorlevel%
