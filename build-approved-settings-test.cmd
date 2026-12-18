@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\settings-native mkdir artifacts\settings-native
rc /nologo /fo artifacts\settings-native\mnemosyne-brand.res mnemosyne-brand.rc
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 %* MMfreeSetup.cpp /Fe:artifacts\settings-native\MMfreeSetup.exe /Fo:artifacts\settings-native\MMfreeSetup.obj /link artifacts\settings-native\mnemosyne-brand.res winhttp.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 %* tip_settings.cpp /Fe:artifacts\settings-native\tip_settings.exe /Fo:artifacts\settings-native\tip_settings.obj /link artifacts\settings-native\mnemosyne-brand.res winhttp.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 %* tests\native-approved-settings.cpp /Fe:artifacts\settings-native\native-approved-settings.exe /Fo:artifacts\settings-native\native-approved-settings.obj /link artifacts\settings-native\mnemosyne-brand.res gdiplus.lib gdi32.lib user32.lib ole32.lib
if errorlevel 1 exit /b 1
artifacts\settings-native\native-approved-settings.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 %* tests\native-approved-settings-actions.cpp /Fe:artifacts\settings-native\native-approved-settings-actions.exe /Fo:artifacts\settings-native\native-approved-settings-actions.obj /link artifacts\settings-native\mnemosyne-brand.res winhttp.lib /subsystem:console
if errorlevel 1 exit /b 1
artifacts\settings-native\native-approved-settings-actions.exe
exit /b %errorlevel%
