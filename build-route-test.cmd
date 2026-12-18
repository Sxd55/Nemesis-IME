@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts mkdir artifacts
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE tests\native-candidate-route.cpp /I"webview2_sdk\build\native\include" /Fo:artifacts\native-candidate-route.obj /Fe:artifacts\native-candidate-route.exe /link user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib dwmapi.lib "webview2_sdk\build\native\x64\WebView2LoaderStatic.lib" version.lib
if errorlevel 1 exit /b 1
artifacts\native-candidate-route.exe
exit /b %errorlevel%
