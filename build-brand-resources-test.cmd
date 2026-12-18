@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\brand-resources mkdir artifacts\brand-resources
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 tests\native-brand-resources.cpp /Fo:artifacts\brand-resources\native-brand-resources.obj /Fe:artifacts\brand-resources\native-brand-resources.exe /link user32.lib gdi32.lib gdiplus.lib
if errorlevel 1 exit /b 1
artifacts\brand-resources\native-brand-resources.exe %*
exit /b %errorlevel%
