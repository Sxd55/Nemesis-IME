@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /O2 /EHsc /utf-8 tests\native-ui-probe.cpp /Fe:artifacts\native-ui-probe.exe /Fo:artifacts\native-ui-probe.obj /link user32.lib gdi32.lib gdiplus.lib
