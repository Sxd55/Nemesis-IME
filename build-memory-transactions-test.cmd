@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist artifacts\memory-tests mkdir artifacts\memory-tests
cl /nologo /std:c++17 /EHsc /O2 /utf-8 tip_learn_tool.cpp PinyinEngine.cpp /Fe:artifacts\memory-tests\tip_learn_tool.exe /Fo:artifacts\memory-tests\ /link user32.lib advapi32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /utf-8 tests\native-memory-transactions.cpp PinyinEngine.cpp Lexicon.cpp /Fe:artifacts\memory-tests\native-memory-transactions.exe /Fo:artifacts\memory-tests\ /link user32.lib advapi32.lib
if errorlevel 1 exit /b 1
artifacts\memory-tests\native-memory-transactions.exe
