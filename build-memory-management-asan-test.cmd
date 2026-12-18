@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist artifacts\memory-management-asan mkdir artifacts\memory-management-asan
cl /nologo /std:c++17 /EHsc /Zi /Fd:artifacts\memory-management-asan\memory-v2.pdb /fsanitize=address /Od /utf-8 tests\native-memory-v2-writer.cpp /Fe:artifacts\memory-management-asan\native-memory-v2-writer.exe /Fo:artifacts\memory-management-asan\ /link user32.lib advapi32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /Zi /Fd:artifacts\memory-management-asan\memory-management.pdb /fsanitize=address /Od /utf-8 tests\native-memory-management.cpp PinyinEngine.cpp Lexicon.cpp /Fe:artifacts\memory-management-asan\native-memory-management.exe /Fo:artifacts\memory-management-asan\ /link user32.lib advapi32.lib
if errorlevel 1 exit /b 1
artifacts\memory-management-asan\native-memory-management.exe
