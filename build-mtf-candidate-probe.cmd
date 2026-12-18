@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /fsanitize=address /Zi /DUNICODE /D_UNICODE tools\probe-mtf-candidates.cpp /Foartifacts\candidate-accuracy-20261022\ /Fdartifacts\candidate-accuracy-20261022\mtf-probe.pdb /Feartifacts\candidate-accuracy-20261022\mtf-candidate-probe.exe /link ole32.lib oleaut32.lib uuid.lib
if errorlevel 1 exit /b 1
if not "%~1"=="" "C:\Users\24122\AppData\Local\Python\pythoncore-3.14-64\python.exe" tools\run-mtf-candidate-probe.py "%~1" "%~2" %3
