@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
cl /nologo /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE MMfreeWebUI.cpp /I"webview2_sdk\build\native\include" /Fe:MMfreeWebUI.exe /link user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib dwmapi.lib "webview2_sdk\build\native\x64\WebView2LoaderStatic.lib" version.lib
if errorlevel 1 exit /b 1
del /q MMfreeWebUI.obj >nul 2>nul
echo Successfully built MMfreeWebUI.exe!
endlocal
exit /b 0
