@echo off
setlocal
cd /d "%~dp0.."

rem ============================================================
rem  PolyCalc demo controller launcher
rem    double-click        : run (build first if needed)
rem    batch build         : build only
rem    batch rebuild       : force rebuild
rem ============================================================

set "EXE=PolyCalc demo.exe"
set "MODE=%~1"

if /i "%MODE%"=="build"   goto build
if /i "%MODE%"=="rebuild" goto build
if exist "%EXE%" goto run
goto build

:build
echo Building %EXE% ...
echo.

set "VSDEVCMD="

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -property installationPath 2^>nul`) do set "VSDIR=%%i"
if defined VSDIR if exist "%VSDIR%\Common7\Tools\VsDevCmd.bat" set "VSDEVCMD=%VSDIR%\Common7\Tools\VsDevCmd.bat"

if not defined VSDEVCMD if exist "D:\VisualStudio\Packages\Common7\Tools\VsDevCmd.bat" set "VSDEVCMD=D:\VisualStudio\Packages\Common7\Tools\VsDevCmd.bat"
if not defined VSDEVCMD if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" set "VSDEVCMD=%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat"
if not defined VSDEVCMD if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Professional\Common7\Tools\VsDevCmd.bat" set "VSDEVCMD=%ProgramFiles%\Microsoft Visual Studio\2022\Professional\Common7\Tools\VsDevCmd.bat"
if not defined VSDEVCMD if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\Common7\Tools\VsDevCmd.bat" set "VSDEVCMD=%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\Common7\Tools\VsDevCmd.bat"

if defined VSDEVCMD goto build_msvc

where g++ >nul 2>nul
if errorlevel 1 goto no_compiler
goto build_gpp

:build_msvc
call "%VSDEVCMD%" -arch=x64 -host_arch=x64 >nul 2>nul
cl /nologo /EHsc /std:c++17 /utf-8 /O2 src\import_demo.cpp /link /SUBSYSTEM:WINDOWS "/OUT:%EXE%"
if errorlevel 1 goto build_failed
goto afterbuild

:build_gpp
g++ -std=c++17 -O2 src\import_demo.cpp -o "%EXE%" -mwindows -luser32 -lcomdlg32
if errorlevel 1 goto build_failed
goto afterbuild

:build_failed
echo.
echo Build failed.
pause
exit /b 1

:no_compiler
echo.
echo Neither Visual Studio nor g++ was found. Install one of them, or
echo open import_demo.cpp in Visual Studio and build manually.
pause
exit /b 1

:afterbuild
if /i "%MODE%"=="build" goto fin
if /i "%MODE%"=="rebuild" goto fin

:run
start "" "%~dp0%EXE%"

:fin
endlocal
exit /b 0
