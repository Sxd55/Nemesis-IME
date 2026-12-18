@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\diagnostic-session mkdir artifacts\diagnostic-session
cl /nologo /std:c++17 /EHsc /W4 /utf-8 /DUNICODE /D_UNICODE %* tests\native-diagnostic-session.cpp /Fe:artifacts\diagnostic-session\native-diagnostic-session.exe /Fo:artifacts\diagnostic-session\ /link advapi32.lib user32.lib
if errorlevel 1 exit /b 1
artifacts\diagnostic-session\native-diagnostic-session.exe
exit /b %errorlevel%
