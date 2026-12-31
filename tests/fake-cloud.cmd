@echo off
setlocal EnableExtensions DisableDelayedExpansion
rem Does a scan make a cloud client download anything? See tests\fake_cloud.c.
rem Needs Windows 10 or 11 and the same tools as build-and-run.cmd. OneDrive is not needed.
rem Writes only to TEMP and cleans up after itself.
pushd "%~dp0.." || exit /b 1
set "WORK="
if not exist "tests\fake_cloud.c" (
    echo ERROR: tests\fake_cloud.c not found.
    goto :failed
)
set "VSDEV="
if defined VSINSTALLDIR if exist "%VSINSTALLDIR%\Common7\Tools\VsDevCmd.bat" set "VSDEV=%VSINSTALLDIR%\Common7\Tools\VsDevCmd.bat"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not defined VSDEV if exist "%VSWHERE%" (
    for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDEV=%%I\Common7\Tools\VsDevCmd.bat"
)
if not defined VSDEV (
    echo ERROR: Visual Studio C++ Build Tools not found.
    goto :failed
)
if not exist "%VSDEV%" (
    echo ERROR: VsDevCmd.bat not found.
    goto :failed
)
echo Initializing Visual Studio x64 developer environment...
call "%VSDEV%" -arch=amd64 -host_arch=amd64
if errorlevel 1 goto :failed
rem A new folder for the program: mkdir fails if the name is taken, so nothing foreign is touched.
set "WORK=%TEMP%\bloodcell-fake-cloud-build-%RANDOM%-%RANDOM%-%RANDOM%"
mkdir "%WORK%"
if errorlevel 1 (
    set "WORK="
    echo ERROR: could not create a new folder in TEMP. Run this file again.
    goto :failed
)
set "EXE=%WORK%\fake-cloud.exe"
rem Blood itself compiles the scanner with Clang; cl.exe is the fallback.
set "CLANG="
for %%C in (clang.exe) do if not "%%~$PATH:C"=="" set "CLANG=%%~$PATH:C"
if not defined CLANG if exist "%ProgramFiles%\LLVM\bin\clang.exe" set "CLANG=%ProgramFiles%\LLVM\bin\clang.exe"
if not defined CLANG if exist "%VCINSTALLDIR%Tools\Llvm\x64\bin\clang.exe" set "CLANG=%VCINSTALLDIR%Tools\Llvm\x64\bin\clang.exe"
if defined CLANG (
    echo Compiling with Clang...
    "%CLANG%" --target=x86_64-pc-windows-msvc -std=c17 -O1 -D_CRT_SECURE_NO_WARNINGS "tests\fake_cloud.c" -o "%EXE%"
) else (
    echo Compiling with MSVC...
    cl.exe /nologo /std:c17 /O1 /D_CRT_SECURE_NO_WARNINGS "tests\fake_cloud.c" "/Fe%EXE%" "/Fo%WORK%\fake-cloud.obj"
)
if errorlevel 1 goto :failed
if not exist "%EXE%" goto :failed
"%EXE%"
set "RESULT=%ERRORLEVEL%"
call :clean
popd
exit /b %RESULT%
:failed
echo The test was not run.
call :clean
popd
exit /b 2
:clean
if not defined WORK exit /b 0
if exist "%WORK%\fake-cloud.exe" del "%WORK%\fake-cloud.exe"
if exist "%WORK%\fake-cloud.obj" del "%WORK%\fake-cloud.obj"
rmdir "%WORK%"
exit /b 0
