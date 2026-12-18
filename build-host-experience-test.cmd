@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\experience-20261021 mkdir artifacts\experience-20261021
cl /nologo /std:c++17 /EHsc /O2 /utf-8 /I. tests\native-host-experience.cpp /Fo:artifacts\experience-20261021\native-host-experience.obj /Fe:artifacts\experience-20261021\native-host-experience.exe /link user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib dwmapi.lib version.lib
if errorlevel 1 exit /b 1
artifacts\experience-20261021\native-host-experience.exe > artifacts\experience-20261021\host-results.txt
exit /b %errorlevel%
