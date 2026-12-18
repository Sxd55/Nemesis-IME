@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /std:c++17 /EHsc /O2 /utf-8 tests\native-typing-quality.cpp PinyinEngine.cpp Lexicon.cpp /Fe:artifacts\native-typing-quality.exe /Fo:artifacts\ /link user32.lib advapi32.lib
if errorlevel 1 exit /b 1
artifacts\native-typing-quality.exe
