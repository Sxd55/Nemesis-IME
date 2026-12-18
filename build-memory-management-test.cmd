@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist artifacts\memory-management-tests mkdir artifacts\memory-management-tests
cl /nologo /std:c++17 /EHsc /O2 /utf-8 tests\native-memory-v2-writer.cpp /Fe:artifacts\memory-management-tests\native-memory-v2-writer.exe /Fo:artifacts\memory-management-tests\ /link user32.lib advapi32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /utf-8 tests\native-memory-management.cpp PinyinEngine.cpp Lexicon.cpp /Fe:artifacts\memory-management-tests\native-memory-management.exe /Fo:artifacts\memory-management-tests\ /link user32.lib advapi32.lib
if errorlevel 1 exit /b 1
artifacts\memory-management-tests\native-memory-management.exe
