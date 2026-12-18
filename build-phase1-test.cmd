@echo off
setlocal
cd /d "%~dp0"
"C:\Users\24122\AppData\Local\Python\pythoncore-3.14-64\python.exe" tools\prepare-windows-tsf-tests.py
if %errorlevel% neq 0 exit /b %errorlevel%
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if %errorlevel% neq 0 exit /b %errorlevel%
if not exist artifacts\phase1 mkdir artifacts\phase1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /bigobj /fsanitize=address /Zi /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN /FI"%CD%\tests\commit-isolated-ipc.h" tests\native-phase1-fixes.cpp CandidateWindow.cpp WindowsPinyin.cpp PinyinEngine.cpp Lexicon.cpp CscLog.cpp LicenseCheck.cpp /I"%CD%\artifacts\windows-engine-20261021" /I"%CD%\tests" /Foartifacts\phase1\ /Fdartifacts\phase1\native-phase1-fixes.pdb /Feartifacts\phase1\native-phase1-fixes.exe /link windowsapp.lib ole32.lib oleaut32.lib advapi32.lib user32.lib gdi32.lib uuid.lib bcrypt.lib iphlpapi.lib shell32.lib gdiplus.lib
if %errorlevel% neq 0 exit /b %errorlevel%
artifacts\phase1\native-phase1-fixes.exe
if %errorlevel% neq 0 exit /b %errorlevel%
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /fsanitize=address /Zi /DUNICODE /D_UNICODE tests\native-webui-phase1.cpp /I"webview2_sdk\build\native\include" /Foartifacts\phase1\native-webui-phase1.obj /Fdartifacts\phase1\native-webui-phase1.pdb /Feartifacts\phase1\native-webui-phase1.exe /link user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib dwmapi.lib "webview2_sdk\build\native\x64\WebView2LoaderStatic.lib" version.lib
if %errorlevel% neq 0 exit /b %errorlevel%
artifacts\phase1\native-webui-phase1.exe
exit /b %errorlevel%
