@echo off
setlocal
cd /d "%~dp0"
"C:\Users\24122\AppData\Local\Python\pythoncore-3.14-64\python.exe" tools\freeze-windows-legacy-baseline.py
if errorlevel 1 exit /b 1
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /utf-8 artifacts\windows-engine-20261021\baseline-source\tests\native-quality-benchmark.cpp artifacts\windows-engine-20261021\baseline-source\PinyinEngine.cpp artifacts\windows-engine-20261021\baseline-source\Lexicon.cpp /Foartifacts\windows-engine-20261021\baseline-source\ /Feartifacts\windows-engine-20261021\baseline-release\legacy-benchmark-source-build.exe /link user32.lib advapi32.lib
