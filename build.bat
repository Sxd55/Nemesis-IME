@echo off
rem ============================================================
rem build.bat - build minimal TSF TIP (x64) -> tip_x64.dll
rem              plus engine self-test -> test_engine.exe
rem Requires VS Build Tools (cl.exe) + Windows SDK
rem ASCII-only, and no parenthesised blocks: the vcvars path
rem contains "(x86)" which breaks cmd parsing inside ( ) blocks.
rem ============================================================
setlocal
cd /d "%~dp0"

set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" goto NOVCVARS

echo [1/4] loading MSVC x64 environment...
call "%VCVARS%" >nul
if errorlevel 1 goto VCENVFAIL

set "SRC_DLL=TextService.cpp DllMain.cpp Register.cpp WindowsPinyin.cpp CandidateWindow.cpp CscLog.cpp LicenseCheck.cpp"
set "SRC_LIC=test_license.cpp LicenseCheck.cpp"
set "SRC_EXE=test_engine.cpp PinyinEngine.cpp Lexicon.cpp"
set "SRC_LOADER=test_loader.cpp PinyinEngine.cpp Lexicon.cpp"
set "SRC_ENABLE=tip_enable.cpp"
set "SRC_COVER=test_coverage.cpp PinyinEngine.cpp Lexicon.cpp"
set "SRC_LEARN=test_learn.cpp PinyinEngine.cpp CscLog.cpp"
set "SRC_LEARNTOOL=tip_learn_tool.cpp PinyinEngine.cpp"
set "SRC_CANDWIN=test_candwin.cpp CandidateWindow.cpp"

echo [2/7] compiling tip_x64.dll ...
if not exist artifacts\brand mkdir artifacts\brand
rc /nologo /fo artifacts\brand\mnemosyne-brand.res mnemosyne-brand.rc
if errorlevel 1 goto CLFAIL
rc /nologo /fo artifacts\brand\windows-engine-notice.res windows-engine-notice.rc
if errorlevel 1 goto CLFAIL
cl /nologo /std:c++17 /LD /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX %SRC_DLL% /link artifacts\brand\mnemosyne-brand.res artifacts\brand\windows-engine-notice.res /DEF:tip.def /OUT:tip_x64.dll /MAP:tip_x64.map windowsapp.lib ole32.lib oleaut32.lib advapi32.lib user32.lib gdi32.lib uuid.lib bcrypt.lib iphlpapi.lib shell32.lib gdiplus.lib
if errorlevel 1 goto CLFAIL
del /q *.obj >nul 2>nul

echo [3/7] compiling test_engine.exe ...
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE %SRC_EXE% /Fe:test_engine.exe /link ole32.lib user32.lib gdi32.lib uuid.lib
if errorlevel 1 goto EXEFAIL
del /q *.obj >nul 2>nul

echo [4/7] compiling test_loader.exe ...
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE %SRC_LOADER% /Fe:test_loader.exe /link ole32.lib user32.lib gdi32.lib uuid.lib
if errorlevel 1 goto LOADERFAIL
del /q *.obj >nul 2>nul

echo [5/7] compiling tip_enable.exe ...
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE %SRC_ENABLE% /Fe:tip_enable.exe /link ole32.lib oleaut32.lib user32.lib
if errorlevel 1 goto ENABLEFAIL
del /q *.obj >nul 2>nul

echo [6/9] compiling test_coverage.exe ...
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE %SRC_COVER% /Fe:test_coverage.exe /link ole32.lib user32.lib
if errorlevel 1 goto COVERFAIL
del /q *.obj >nul 2>nul

echo [7/9] compiling test_learn.exe ...
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE %SRC_LEARN% /Fe:test_learn.exe /link ole32.lib user32.lib
if errorlevel 1 goto LEARNFAIL
del /q *.obj >nul 2>nul

echo [8/9] compiling tip_learn_tool.exe ...
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE %SRC_LEARNTOOL% /Fe:tip_learn_tool.exe /link ole32.lib user32.lib
if errorlevel 1 goto TOOLFAIL
del /q *.obj >nul 2>nul

echo [8b/10] compiling test_license.exe ...
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE %SRC_LIC% /Fe:test_license.exe /link bcrypt.lib iphlpapi.lib advapi32.lib
if errorlevel 1 goto LICFAIL
del /q *.obj >nul 2>nul

echo [9/11] compiling test_candwin.exe ...
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE %SRC_CANDWIN% /Fe:test_candwin.exe /link ole32.lib user32.lib gdi32.lib advapi32.lib shell32.lib gdiplus.lib
if errorlevel 1 goto CANDWINFAIL
del /q *.obj >nul 2>nul

echo [10/12] compiling MMfreeSetup.exe (Unified Single-EXE Installer and Settings Center) ...
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE MMfreeSetup.cpp /Fe:MMfreeSetup.exe /link user32.lib gdi32.lib shell32.lib advapi32.lib ole32.lib dwmapi.lib gdiplus.lib comdlg32.lib comctl32.lib
if errorlevel 1 goto SETUPFAIL
del /q *.obj >nul 2>nul

echo [11/12] compiling MMfreeWebUI.exe (WebView2 Transparent Candidate Host) ...
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE MMfreeWebUI.cpp /I"webview2_sdk\build\native\include" /Fe:MMfreeWebUI.exe /link user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib dwmapi.lib "webview2_sdk\build\native\x64\WebView2LoaderStatic.lib" version.lib
if errorlevel 1 goto WEBUIFAIL
del /q *.obj >nul 2>nul

del /q *.lib *.exp >nul 2>nul

echo [12/12] done. artifacts:
dir /b tip_x64.dll
dir /b test_engine.exe
dir /b test_loader.exe
dir /b tip_enable.exe
dir /b test_coverage.exe
dir /b test_learn.exe
dir /b tip_learn_tool.exe
dir /b test_candwin.exe
dir /b MMfreeSetup.exe
dir /b MMfreeWebUI.exe
endlocal
exit /b 0

:NOVCVARS
echo [ERROR] vcvars64.bat not found:
echo %VCVARS%
endlocal
exit /b 1

:VCENVFAIL
echo [ERROR] vcvars64.bat failed
endlocal
exit /b 1

:CLFAIL
echo [ERROR] DLL compile/link failed
endlocal
exit /b 1

:EXEFAIL
echo [ERROR] test exe compile/link failed
endlocal
exit /b 1

:LOADERFAIL
echo [ERROR] test_loader compile/link failed
endlocal
exit /b 1

:ENABLEFAIL
echo [ERROR] tip_enable compile/link failed
endlocal
exit /b 1

:COVERFAIL
echo [ERROR] test_coverage compile/link failed
endlocal
exit /b 1

:LEARNFAIL
echo [ERROR] test_learn compile/link failed
endlocal
exit /b 1

:TOOLFAIL
echo [ERROR] tip_learn_tool compile/link failed
endlocal
exit /b 1

:CANDWINFAIL
echo [ERROR] test_candwin.exe compile/link failed
endlocal
exit /b 1

:LICFAIL
echo [ERROR] test_license.exe compile/link failed
endlocal
exit /b 1

:SETTINGSFAIL
echo [ERROR] tip_settings.exe compile/link failed
endlocal
exit /b 1

:SETUPFAIL
echo [ERROR] MMfreeSetup.exe compile/link failed
endlocal
exit /b 1

:WEBUIFAIL
echo [ERROR] MMfreeWebUI.exe compile/link failed
endlocal
exit /b 1
