@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\abbreviation-quality mkdir artifacts\abbreviation-quality
cl /nologo /std:c++17 /EHsc /Zi /Fd:artifacts\abbreviation-quality\quality.pdb /fsanitize=address /Od /utf-8 tests\native-abbreviation-quality.cpp PinyinEngine.cpp Lexicon.cpp /Fo:artifacts\abbreviation-quality\ /Fe:artifacts\abbreviation-quality\native-abbreviation-quality.exe /link user32.lib advapi32.lib
if errorlevel 1 exit /b 1
artifacts\abbreviation-quality\native-abbreviation-quality.exe %*
exit /b %errorlevel%
