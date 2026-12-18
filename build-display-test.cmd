@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /O2 /EHsc /utf-8 tests\native-display-regression.cpp /Fe:artifacts\native-display-regression.exe /Fo:artifacts\native-display-regression.obj /link user32.lib
