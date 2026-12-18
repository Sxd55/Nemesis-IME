@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /O2 /EHsc /utf-8 tests\native-placement-regression.cpp /Fe:artifacts\native-placement-regression.exe /Fo:artifacts\native-placement-regression.obj /link user32.lib
