@echo off
setlocal enabledelayedexpansion

REM ---------------------------------------------------------------
REM QtScrcpy local build verifier (Windows)
REM - Kills running QtScrcpy to avoid output locks
REM - Configures (if needed) and builds via CMake + VS2019 generator
REM - Optional deploy step using windeployqt
REM ---------------------------------------------------------------

set ROOT=%~dp0..\..\
for %%i in ("%ROOT%") do set ROOT=%%~fi

set BUILD_MODE=RelWithDebInfo
set CPU_MODE=x64

if not "%1"=="" set BUILD_MODE=%1
if not "%2"=="" set CPU_MODE=%2

REM Qt root: pass full Qt root that contains msvc2019_64 (or msvc2019) subfolder
set QT_ROOT=%ENV_QT_PATH%
if not "%3"=="" set QT_ROOT=%3

if "%QT_ROOT%"=="" (
  echo [verify] ERROR: QT_ROOT not provided. Pass as 3rd arg or set ENV_QT_PATH.
  echo        Example: verify_local.bat RelWithDebInfo x64 L:\workspace\qt\5.15.2
  exit /b 2
)

REM Normalize trailing backslash
if "%QT_ROOT:~-1%"=="\" set QT_ROOT=%QT_ROOT:~0,-1%

REM Pick Qt cmake prefix path exactly like CI script expects
set QT_CMAKE_PATH=%QT_ROOT%\msvc2019\lib\cmake\Qt5
set WDEPLOY=%QT_ROOT%\msvc2019\bin\windeployqt.exe
set CMAKE_VS_ARCH=Win32

if /i "%CPU_MODE%"=="x64" (
  set QT_CMAKE_PATH=%QT_ROOT%\msvc2019_64\lib\cmake\Qt5
  set WDEPLOY=%QT_ROOT%\msvc2019_64\bin\windeployqt.exe
  set CMAKE_VS_ARCH=x64
)

echo [verify] ROOT=%ROOT%
echo [verify] MODE=%BUILD_MODE% CPU=%CPU_MODE%
echo [verify] QT_CMAKE_PATH=%QT_CMAKE_PATH%

REM 1) Kill QtScrcpy to avoid file locks
echo [verify] Stopping running QtScrcpy (if any)...
taskkill /f /im QtScrcpy.exe >nul 2>nul

REM 2) Clean output directory (best-effort)
if exist "%ROOT%output" (
  echo [verify] Removing output directory...
  rmdir /s /q "%ROOT%output" 2>nul
)

REM 3) Find cmake (prefer PATH; then VS2022 CMake; then VS2019 CMake; then common install path)
set CMAKE_EXE=
for /f "delims=" %%p in ('where cmake 2^>nul') do (
  set CMAKE_EXE=%%p
  goto :cmake_found
)

REM Try Visual Studio 2022 bundled CMake (Community/Professional/Enterprise/BuildTools)
set VS2022_ROOT=%ProgramFiles%\Microsoft Visual Studio\2022\Community
if exist "%VS2022_ROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" set CMAKE_EXE=%VS2022_ROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
if "%CMAKE_EXE%"=="" (
  set VS2022_ROOT=%ProgramFiles%\Microsoft Visual Studio\2022\Professional
  if exist "%VS2022_ROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" set CMAKE_EXE=%VS2022_ROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
)
if "%CMAKE_EXE%"=="" (
  set VS2022_ROOT=%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise
  if exist "%VS2022_ROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" set CMAKE_EXE=%VS2022_ROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
)
if "%CMAKE_EXE%"=="" (
  set VS2022_ROOT=%ProgramFiles%\Microsoft Visual Studio\2022\BuildTools
  if exist "%VS2022_ROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" set CMAKE_EXE=%VS2022_ROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
)

REM Common standalone CMake installs
if "%CMAKE_EXE%"=="" if exist "%ProgramFiles%\CMake\bin\cmake.exe" set CMAKE_EXE=%ProgramFiles%\CMake\bin\cmake.exe
if "%CMAKE_EXE%"=="" if exist "%ProgramFiles(x86)%\CMake\bin\cmake.exe" set CMAKE_EXE=%ProgramFiles(x86)%\CMake\bin\cmake.exe

REM Try VS2019 default CMake location
if "%CMAKE_EXE%"=="" if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\2019\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" set CMAKE_EXE=%ProgramFiles(x86)%\Microsoft Visual Studio\2019\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
if "%CMAKE_EXE%"=="" if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\2019\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" set CMAKE_EXE=%ProgramFiles(x86)%\Microsoft Visual Studio\2019\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
if "%CMAKE_EXE%"=="" if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\2019\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" set CMAKE_EXE=%ProgramFiles(x86)%\Microsoft Visual Studio\2019\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe

:cmake_found
if "%CMAKE_EXE%"=="" (
  echo [verify] ERROR: cmake.exe not found.
  echo        Install CMake or add it to PATH.
  echo        Or install Visual Studio CMake tools.
  exit /b 3
)

echo [verify] Using CMake: %CMAKE_EXE%

REM 4) Configure + build in a temp dir under ci\build_temp (same as CI)
set TEMP_DIR=%~dp0build_temp
if exist "%TEMP_DIR%" rmdir /s /q "%TEMP_DIR%" 2>nul
mkdir "%TEMP_DIR%"
pushd "%TEMP_DIR%"

REM Prefer VS2022 generator if we are using VS2022 toolchain
set CMAKE_GENERATOR=Visual Studio 17 2022

set CMAKE_PARAMS=-DCMAKE_PREFIX_PATH=%QT_CMAKE_PATH% -DCMAKE_BUILD_TYPE=%BUILD_MODE% -G "%CMAKE_GENERATOR%" -A %CMAKE_VS_ARCH%
echo [verify] cmake params: %CMAKE_PARAMS%

"%CMAKE_EXE%" %CMAKE_PARAMS% "%ROOT%"
if not %errorlevel%==0 (
  echo [verify] ERROR: cmake configure failed
  popd
  exit /b 10
)

"%CMAKE_EXE%" --build . --config %BUILD_MODE% -j8
if not %errorlevel%==0 (
  echo [verify] ERROR: build failed
  popd
  exit /b 11
)

popd

echo [verify] Build OK.

REM 5) Optional deploy (only if built exe exists)
set EXE_PATH=%ROOT%output\%CPU_MODE%\%BUILD_MODE%\QtScrcpy.exe
if exist "%EXE_PATH%" (
  if exist "%WDEPLOY%" (
    echo [verify] Running windeployqt...
    "%WDEPLOY%" "%EXE_PATH%"
  ) else (
    echo [verify] NOTE: windeployqt not found at %WDEPLOY%
  )
) else (
  echo [verify] NOTE: Built exe not found at %EXE_PATH% (deploy skipped)
)

echo [verify] DONE
exit /b 0

