@echo off
setlocal enabledelayedexpansion
chcp 65001 >nul

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo [ERROR] vswhere.exe not found. Please install Visual Studio 2022 with C++ Desktop workload.
    exit /b 1
)

for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -property installationPath`) do set "VSINSTALL=%%i"
if not defined VSINSTALL (
    echo [ERROR] Visual Studio installation not found.
    exit /b 1
)

call "%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 (
    echo [ERROR] Failed to initialize MSVC x64 build environment.
    exit /b 1
)

echo [1/2] Building and running core unit tests...
cl /nologo /std:c++17 /EHsc /utf-8 /W4 /O2 /Isrc /Fe:test_core.exe tests\test_core.cpp src\calc24_core.cpp
if errorlevel 1 exit /b 1
.\test_core.exe
if errorlevel 1 exit /b 1

echo [2/2] Building EasyX GUI executable (calc24.exe)...
cl /nologo /std:c++17 /EHsc /utf-8 /DUNICODE /D_UNICODE /W4 /O2 /Isrc /Fe:calc24.exe src\main.cpp src\calc24_core.cpp user32.lib gdi32.lib shell32.lib /link /LIBPATH:"%VSINSTALL%\VC\Auxiliary\VS\lib\x64" /SUBSYSTEM:WINDOWS
if errorlevel 1 exit /b 1

del /q calc24_core.obj main.obj test_core.obj 2>nul

echo [SUCCESS] Built calc24.exe successfully!
endlocal
