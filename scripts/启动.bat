@echo off
setlocal
cd /d "%~dp0.."

set "EXE=PolyCalc.exe"

rem 传入 rebuild 参数可强制重新编译：启动.bat rebuild
if /i "%~1"=="rebuild" goto build
if exist "%EXE%" goto run

:build
echo 正在编译 main.cpp，请稍候...
echo.

set "VSDEVCMD="

rem 1) 优先用 vswhere 定位 Visual Studio
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -property installationPath 2^>nul`) do set "VSDIR=%%i"
if defined VSDIR if exist "%VSDIR%\Common7\Tools\VsDevCmd.bat" set "VSDEVCMD=%VSDIR%\Common7\Tools\VsDevCmd.bat"

rem 2) 常见安装位置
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
cl /nologo /EHsc /std:c++17 /utf-8 /Fo"%TEMP%\polycalc_build.obj" src\main.cpp /link /SUBSYSTEM:WINDOWS /OUT:"%EXE%"
if errorlevel 1 goto build_failed
goto run

:build_gpp
g++ -std=c++17 src\main.cpp -o "%EXE%" -mwindows
if errorlevel 1 goto build_failed
goto run

:build_failed
echo.
echo 编译失败：请关闭正在运行的 PolyCalc.exe 后重试，
echo 并确认 Visual Studio 已安装“使用 C++ 的桌面开发”组件。
pause
exit /b 1

:no_compiler
echo 未找到 Visual Studio 或 g++，无法自动编译。
echo 请用 Visual Studio 打开 main.cpp 编译生成 PolyCalc.exe 后再运行本脚本。
pause
exit /b 1

:run
start "" "%~dp0%EXE%"
endlocal
