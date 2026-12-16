@echo off
setlocal EnableExtensions EnableDelayedExpansion

REM ============================================================================
REM  QtScrcpy  Windows standalone build script
REM  不依赖 VS Code / CMake Tools：自动探测 MSVC、CMake、Ninja、Qt5。
REM
REM  用法（在仓库根目录或任意目录执行均可）:
REM      scripts\build_win.bat [Debug|Release|RelWithDebInfo|MinSizeRel] [选项]
REM
REM  选项:
REM      --qt <dir>         指定 Qt 目录，可为 <Qt>/5.15.2/msvc2019_64、
REM                         <Qt>/5.15.2，或 kit 目录本身
REM      --build-dir <dir>  构建目录（默认 <repo>\build，与编辑器共用可复用中间产物）
REM      --fresh            删除构建目录后全量重新配置
REM      --deploy           构建后执行 windeployqt 部署 Qt 运行时
REM      --run              构建后在 output 目录启动 QtScrcpy.exe
REM      --no-kill          不自动结束正在运行的 QtScrcpy.exe（默认会先结束，避免链接失败）
REM      -j <N>             并行任务数（默认交给 Ninja）
REM      -h, --help         显示帮助
REM
REM  环境变量覆盖自动探测:
REM      QTSCRCPY_QT_DIR    Qt 目录（也接受 CI 用的 ENV_QT_PATH）
REM      QTSCRCPY_CMAKE     cmake.exe 完整路径
REM      QTSCRCPY_NINJA     ninja.exe 完整路径
REM
REM  退出码: 0 成功 / 2 参数错误 / 3 缺少 Qt / 4 缺少 CMake / 5 缺少 Ninja
REM          6 缺少 MSVC / 10 配置失败 / 11 编译失败 / 12 windeployqt 失败
REM          13 --fresh 未能清空构建目录
REM ============================================================================

set "ROOT=%~dp0.."
pushd "%ROOT%" 2>nul || (
    echo [build] ERROR: 无法定位仓库根目录
    exit /b 2
)
set "ROOT=%CD%"
popd

set "CONFIG=Debug"
set "BUILD_DIR="
set "FRESH=0"
set "DEPLOY=0"
set "RUN_APP=0"
set "DO_KILL=1"
set "JOBS="
set "QT_ARG="

:parse_args
if "%~1"=="" goto args_done
set "ARG=%~1"
if /i "!ARG!"=="debug"          ( set "CONFIG=Debug"          & shift & goto parse_args )
if /i "!ARG!"=="release"        ( set "CONFIG=Release"        & shift & goto parse_args )
if /i "!ARG!"=="relwithdebinfo" ( set "CONFIG=RelWithDebInfo" & shift & goto parse_args )
if /i "!ARG!"=="minsizerel"     ( set "CONFIG=MinSizeRel"     & shift & goto parse_args )
if /i "!ARG!"=="--fresh"        ( set "FRESH=1"               & shift & goto parse_args )
if /i "!ARG!"=="--deploy"       ( set "DEPLOY=1"              & shift & goto parse_args )
if /i "!ARG!"=="--run"          ( set "RUN_APP=1"             & shift & goto parse_args )
if /i "!ARG!"=="--no-kill"      ( set "DO_KILL=0"             & shift & goto parse_args )
if /i "!ARG!"=="--qt"           ( set "QT_ARG=%~2"            & shift & shift & goto parse_args )
if /i "!ARG!"=="--build-dir"    ( set "BUILD_DIR=%~2"          & shift & shift & goto parse_args )
if /i "!ARG!"=="-j"             ( set "JOBS=%~2"              & shift & shift & goto parse_args )
if /i "!ARG!"=="-h"             goto usage
if /i "!ARG!"=="--help"         goto usage
echo [build] ERROR: unknown argument "%ARG%"
echo.
goto usage_err

:usage
echo QtScrcpy standalone build script
echo.
echo   scripts\build_win.bat [Debug^|Release^|RelWithDebInfo^|MinSizeRel] [options]
echo.
echo   --qt ^<dir^>         Qt directory (kit dir, or parent containing it^)
echo   --build-dir ^<dir^>  build directory (default: ^<repo^>\build^)
echo   --fresh            wipe build directory and reconfigure from scratch
echo   --deploy           run windeployqt after build
echo   --run              launch QtScrcpy.exe after build
echo   --no-kill          do not kill running QtScrcpy.exe
echo   -j ^<N^>             parallel jobs
exit /b 2

:usage_err
exit /b 2

:args_done
if not defined BUILD_DIR set "BUILD_DIR=%ROOT%\build"
for %%i in ("%BUILD_DIR%") do set "BUILD_DIR=%%~fi"

echo ===========================================================================
echo  [build] QtScrcpy %CONFIG% on Windows
echo ===========================================================================

REM ---------------------------------------------------------------- MSVC -----
call :find_vs
if not defined VSROOT (
    echo [build] ERROR: 找不到 Visual Studio ^(需要 C++ 桌面开发工作负载^)。
    exit /b 6
)
set "VCVARS=%VSROOT%\VC\Auxiliary\Build\vcvars64.bat"
call "%VCVARS%" >nul
if errorlevel 1 (
    echo [build] ERROR: 调用 vcvars64.bat 失败: "%VCVARS%"
    exit /b 6
)
where cl.exe >nul 2>nul
if errorlevel 1 (
    echo [build] ERROR: vcvars64 之后仍找不到 cl.exe
    exit /b 6
)

REM --------------------------------------------------------------- CMake -----
call :find_cmake
if not defined CMAKE_EXE (
    echo [build] ERROR: 找不到 cmake.exe。请设置 QTSCRCPY_CMAKE 或把 cmake 加入 PATH。
    exit /b 4
)

REM --------------------------------------------------------------- Ninja -----
call :find_ninja
if not defined NINJA_EXE (
    echo [build] ERROR: 找不到 ninja.exe。请设置 QTSCRCPY_NINJA 或把 ninja 加入 PATH。
    exit /b 5
)

REM ------------------------------------------------------------------ Qt -----
call :find_qt
if not defined QT_KIT (
    echo [build] ERROR: 找不到 Qt5。请用 --qt ^<dir^> 或设置 QTSCRCPY_QT_DIR。
    exit /b 3
)
set "QT_CMAKE_DIR=%QT_KIT%\lib\cmake"

echo.
echo   MSVC      : %VSROOT%
echo   CMake     : %CMAKE_EXE%
echo   Ninja     : %NINJA_EXE%
echo   Qt        : %QT_KIT%
echo   Build dir : %BUILD_DIR%
echo   Config    : %CONFIG%
echo   Output    : %ROOT%\output\x64\%CONFIG%
echo.

REM ---------------------------------------------------------------- build -----
if "%DO_KILL%"=="1" (
    taskkill /f /im QtScrcpy.exe >nul 2>nul
    taskkill /f /im qtscrcpy-cli.exe >nul 2>nul
)

if "%FRESH%"=="1" (
    if exist "%BUILD_DIR%" (
        echo [build] --fresh: 删除 %BUILD_DIR%
        rmdir /s /q "%BUILD_DIR%" 2>nul
        REM rmdir 对被占用的文件只做"尽力删除"，而且**仍然返回 0**，
        REM 所以必须自己复查，否则会在半残留目录里 reconfigure（"假的全量重建"）。
        if exist "%BUILD_DIR%" (
            echo.
            echo [build] ERROR: --fresh 未能清空构建目录，仍有文件被占用：
            echo             %BUILD_DIR%
            echo         常见占用者：正在运行的 QtScrcpy.exe / qtscrcpy-cli.exe、
            echo         CMake Tools、cmake-gui、杀软实时扫描。
            echo         请关闭后重试，或改用 --build-dir 换一个目录。
            echo.
            exit /b 13
        )
    )
)

echo [build] configure...
REM 同时指定 CMAKE_PREFIX_PATH（find_package(QT NAMES Qt6 Qt5) 需要）与
REM Qt5_DIR（find_package(Qt5 ...) 直接命中，保证 --qt 切换后不被缓存旧值覆盖）。
"%CMAKE_EXE%" --no-warn-unused-cli -S "%ROOT%" -B "%BUILD_DIR%" -G Ninja ^
    -DCMAKE_MAKE_PROGRAM="%NINJA_EXE%" ^
    -DCMAKE_BUILD_TYPE=%CONFIG% ^
    -DCMAKE_PREFIX_PATH="%QT_CMAKE_DIR%" ^
    -DQt5_DIR="%QT_KIT%\lib\cmake\Qt5"
if errorlevel 1 (
    echo [build] ERROR: cmake configure 失败
    exit /b 10
)

echo [build] compiling...
if defined JOBS (
    "%CMAKE_EXE%" --build "%BUILD_DIR%" -j %JOBS%
) else (
    "%CMAKE_EXE%" --build "%BUILD_DIR%"
)
if errorlevel 1 (
    echo [build] ERROR: 编译失败
    exit /b 11
)

set "EXE=%ROOT%\output\x64\%CONFIG%\QtScrcpy.exe"
if not exist "%EXE%" (
    echo [build] ERROR: 未找到产物 "%EXE%"
    exit /b 11
)
echo [build] OK: %EXE%

REM --------------------------------------------------------------- deploy -----
if "%DEPLOY%"=="1" (
    set "WDEPLOY=%QT_KIT%\bin\windeployqt.exe"
    if not exist "!WDEPLOY!" (
        echo [build] ERROR: 找不到 windeployqt: "!WDEPLOY!"
        exit /b 12
    )
    echo [build] windeployqt...
    "!WDEPLOY!" --compiler-runtime "%EXE%"
    if errorlevel 1 (
        echo [build] ERROR: windeployqt 失败
        exit /b 12
    )
)

REM ------------------------------------------------------------------ run -----
if "%RUN_APP%"=="1" (
    echo [build] 启动 %EXE%
    pushd "%ROOT%\output\x64\%CONFIG%"
    REM 清除外部终端注入的 LANG，避免 Qt 按 en_US 加载英文翻译
    set "LANG="
    set "LC_ALL="
    set "LC_MESSAGES="
    start "" "QtScrcpy.exe"
    popd
)

endlocal & exit /b 0

REM ===========================================================================
REM  subroutines
REM ===========================================================================

:find_vs
set "VSROOT="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2^>nul`) do set "VSROOT=%%i"
)
if defined VSROOT if exist "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" goto :eof
set "VSROOT="
call :vs_try "%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise"
call :vs_try "%ProgramFiles%\Microsoft Visual Studio\2022\Professional"
call :vs_try "%ProgramFiles%\Microsoft Visual Studio\2022\Community"
call :vs_try "%ProgramFiles%\Microsoft Visual Studio\2022\BuildTools"
call :vs_try "%ProgramFiles(x86)%\Microsoft Visual Studio\2019\Enterprise"
call :vs_try "%ProgramFiles(x86)%\Microsoft Visual Studio\2019\Professional"
call :vs_try "%ProgramFiles(x86)%\Microsoft Visual Studio\2019\Community"
call :vs_try "%ProgramFiles(x86)%\Microsoft Visual Studio\2019\BuildTools"
goto :eof

:vs_try
if defined VSROOT goto :eof
if exist "%~1\VC\Auxiliary\Build\vcvars64.bat" set "VSROOT=%~1"
goto :eof

:find_cmake
set "CMAKE_EXE="
if defined QTSCRCPY_CMAKE if exist "%QTSCRCPY_CMAKE%" set "CMAKE_EXE=%QTSCRCPY_CMAKE%"
if defined CMAKE_EXE goto :eof
call :cmake_try "L:\workspace\qt\Tools\CMake_64\bin\cmake.exe"
call :cmake_try "%VSROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
call :cmake_try "%ProgramFiles%\CMake\bin\cmake.exe"
call :cmake_try "%ProgramFiles(x86)%\CMake\bin\cmake.exe"
if defined CMAKE_EXE goto :eof
for /f "delims=" %%i in ('where cmake 2^>nul') do (
    if not defined CMAKE_EXE set "CMAKE_EXE=%%i"
)
goto :eof

:cmake_try
if defined CMAKE_EXE goto :eof
if exist "%~1" set "CMAKE_EXE=%~1"
goto :eof

:find_ninja
set "NINJA_EXE="
if defined QTSCRCPY_NINJA if exist "%QTSCRCPY_NINJA%" set "NINJA_EXE=%QTSCRCPY_NINJA%"
if defined NINJA_EXE goto :eof
call :ninja_try "%VSROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
call :ninja_try "L:\workspace\qt\Tools\Ninja\ninja.exe"
if defined NINJA_EXE goto :eof
for /f "delims=" %%i in ('where ninja 2^>nul') do (
    if not defined NINJA_EXE set "NINJA_EXE=%%i"
)
goto :eof

:ninja_try
if defined NINJA_EXE goto :eof
if exist "%~1" set "NINJA_EXE=%~1"
goto :eof

:find_qt
set "QT_KIT="
if defined QT_ARG        call :scan_qt_root "%QT_ARG%"
if not defined QT_KIT if defined QTSCRCPY_QT_DIR call :scan_qt_root "%QTSCRCPY_QT_DIR%"
if not defined QT_KIT if defined ENV_QT_PATH      call :scan_qt_root "%ENV_QT_PATH%"
if not defined QT_KIT call :scan_qt_root "L:\workspace\qt"
if not defined QT_KIT call :scan_qt_root "D:\workspace\qt"
if not defined QT_KIT call :scan_qt_root "C:\Qt"
if not defined QT_KIT call :scan_qt_root "D:\Qt"
if not defined QT_KIT call :scan_qt_root "%USERPROFILE%\Qt"
goto :eof

REM 依次尝试: 目录本身是 kit -> 目录\<版本>\msvc*_64
:scan_qt_root
if defined QT_KIT goto :eof
if not exist "%~1" goto :eof
call :try_kit "%~1"
if defined QT_KIT goto :eof
for /d %%V in ("%~1\*") do (
    if not defined QT_KIT for /d %%K in ("%%~V\msvc*_64") do call :try_kit "%%~K"
    if not defined QT_KIT for /d %%K in ("%%~V\msvc*")     do call :try_kit "%%~K"
)
goto :eof

:try_kit
if defined QT_KIT goto :eof
if exist "%~1\bin\qmake.exe" if exist "%~1\lib\cmake\Qt5\Qt5Config.cmake" set "QT_KIT=%~1"
goto :eof
