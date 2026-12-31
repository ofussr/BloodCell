@echo off
setlocal EnableExtensions DisableDelayedExpansion
rem Build and run BloodCell. No changes to Windows execution policy.
pushd "%~dp0" || exit /b 1
if not exist "package.blood" (
    echo ERROR: package.blood not found. Place this script in the project folder.
    goto :failed
)
rem Blood 0.0.26 cannot link on FAT32 or exFAT: it stops with a bare "errno 1".
set "FS="
for /f "usebackq delims=" %%F in (`powershell -NoProfile -Command "(New-Object IO.DriveInfo '%~d0').DriveFormat"`) do set "FS=%%F"
set "FAT="
if /i "%FS%"=="FAT" set "FAT=1"
if /i "%FS%"=="FAT32" set "FAT=1"
if /i "%FS%"=="exFAT" set "FAT=1"
if defined FAT (
    echo ERROR: this folder is on a %FS% drive, and Blood 0.0.26 cannot build there.
    echo Copy the whole folder to an NTFS drive, for example C:, and run this file again.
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
where cl.exe >nul 2>&1
if errorlevel 1 (
    echo ERROR: MSVC compiler not available in developer environment.
    goto :failed
)
where blood >nul 2>&1
if errorlevel 1 (
    echo ERROR: Blood compiler not found in PATH.
    goto :failed
)
blood pkg lock
if errorlevel 1 goto :failed
blood build bloodcell.main --target x86_64-pc-windows-msvc -o BloodCell.exe
if errorlevel 1 goto :failed
if not exist "BloodCell.exe" (
    echo ERROR: Build did not produce BloodCell.exe.
    goto :failed
)
echo Build succeeded. Launching BloodCell...
rem GUI subsystem is set in package.blood. Wait to preserve the exit code.
start "" /wait "%CD%\BloodCell.exe"
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
:failed
echo Build failed. BloodCell.exe was not launched.
popd
exit /b 1
