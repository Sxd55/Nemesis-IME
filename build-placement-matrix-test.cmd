@echo off
setlocal
cd /d "%~dp0"
if not exist artifacts\input-compat-20261021\placement mkdir artifacts\input-compat-20261021\placement
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /W4 /utf-8 tests\native-placement-matrix.cpp /Fo:artifacts\input-compat-20261021\placement\matrix.obj /Fe:artifacts\input-compat-20261021\placement\matrix.exe
if errorlevel 1 exit /b 1
artifacts\input-compat-20261021\placement\matrix.exe
