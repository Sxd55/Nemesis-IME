@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /O2 /EHsc /utf-8 tests\native-preset-persistence.cpp /Fe:artifacts\native-preset-persistence.exe /Fo:artifacts\native-preset-persistence.obj /link user32.lib
