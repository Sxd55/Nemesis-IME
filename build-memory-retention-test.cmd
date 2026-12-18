@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\rea-20261021\memory\build mkdir artifacts\rea-20261021\memory\build
set "retention_name=current"
set "retention_define="
if "%~1"=="baseline" set "retention_name=baseline"
if "%~1"=="baseline" set "retention_define=/DMNEMOSYNE_MEMORY_BASELINE"
cl /nologo /std:c++17 /EHsc /Zi /Fd:artifacts\rea-20261021\memory\build\%retention_name%.pdb /fsanitize=address /Od /utf-8 %retention_define% tests\native-memory-retention.cpp /Fe:artifacts\rea-20261021\memory\build\%retention_name%.exe /Fo:artifacts\rea-20261021\memory\build\%retention_name%.obj /link user32.lib advapi32.lib
if errorlevel 1 exit /b 1
artifacts\rea-20261021\memory\build\%retention_name%.exe
