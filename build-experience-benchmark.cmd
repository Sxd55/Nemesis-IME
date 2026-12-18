@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\typing-20261021\current mkdir artifacts\typing-20261021\current
cl /nologo /std:c++17 /O2 /EHsc /utf-8 tests\native-quality-benchmark.cpp PinyinEngine.cpp Lexicon.cpp /Fo:artifacts\typing-20261021\current\ /Fe:artifacts\typing-20261021\current\benchmark.exe /link user32.lib advapi32.lib
exit /b %errorlevel%
