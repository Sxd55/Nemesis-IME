@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\memory-experience-20261021\build mkdir artifacts\memory-experience-20261021\build
cl /nologo /std:c++17 /EHsc /Zi /Fd:artifacts\memory-experience-20261021\build\experience.pdb /fsanitize=address /Od /utf-8 tests\native-memory-experience.cpp PinyinEngine.cpp Lexicon.cpp /Fe:artifacts\memory-experience-20261021\build\native-memory-experience.exe /Fo:artifacts\memory-experience-20261021\build\ /link user32.lib advapi32.lib
if errorlevel 1 exit /b 1
artifacts\memory-experience-20261021\build\native-memory-experience.exe
