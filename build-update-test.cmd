@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\update-service mkdir artifacts\update-service
cl /nologo /std:c++17 /EHsc /W4 /utf-8 /DUNICODE /D_UNICODE %* tests\native-update-service.cpp /Fe:artifacts\update-service\native-update-service.exe /Fo:artifacts\update-service\ /Fd:artifacts\update-service\update-service.pdb /link winhttp.lib
if errorlevel 1 exit /b 1
artifacts\update-service\native-update-service.exe
exit /b %errorlevel%
