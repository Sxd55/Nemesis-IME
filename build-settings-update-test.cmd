@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\settings-updates mkdir artifacts\settings-updates
cl /nologo /std:c++17 /EHsc /W4 /utf-8 /DUNICODE /D_UNICODE %* tests\native-settings-updates.cpp /Fe:artifacts\settings-updates\native-settings-updates.exe /Fo:artifacts\settings-updates\ /Fd:artifacts\settings-updates\settings-updates.pdb /link winhttp.lib shell32.lib user32.lib
if errorlevel 1 exit /b 1
artifacts\settings-updates\native-settings-updates.exe
exit /b %errorlevel%
