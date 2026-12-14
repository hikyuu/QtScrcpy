# 工具链探测与移植

`scripts/build_win.bat` 的探测逻辑说明。只在需要改脚本、换机器或排查"探测到了错的工具"时读这里。

## 为什么需要 vcvars64

生成器用 **Ninja** 时，CMake 不会自己去加载 Visual Studio 环境，MSVC 需要的 `INCLUDE` / `LIB` / `PATH` 必须由外部提供。
所以脚本第一件事就是找到 VS 安装目录并 `call "<VSROOT>\VC\Auxiliary\Build\vcvars64.bat"`，再校验 `where cl.exe` 是否真的可用。

`ci/win/verify_local.bat` 用的是 `Visual Studio 17 2022` 生成器（CMake 会自己调 vcvars），本脚本刻意改用 Ninja，好处是能和编辑器的 `build/` 目录共用中间产物、增量编译。

## 探测顺序

### MSVC（`VSROOT`）
1. `vswhere.exe -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`
2. 硬编码回退：VS2022 的 Enterprise / Professional / Community / BuildTools，再 VS2019 的同四项
3. 判定标准：存在 `VC\Auxiliary\Build\vcvars64.bat`

### CMake（`CMAKE_EXE`）
1. 环境变量 `QTSCRCPY_CMAKE`
2. `L:\workspace\qt\Tools\CMake_64\bin\cmake.exe` ← **本机实际命中**
3. `%VSROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`
4. `%ProgramFiles%\CMake\bin\cmake.exe`、`%ProgramFiles(x86)%\CMake\bin\cmake.exe`
5. `where cmake`

### Ninja（`NINJA_EXE`）
1. 环境变量 `QTSCRCPY_NINJA`
2. `%VSROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe` ← **本机实际命中**
3. `L:\workspace\qt\Tools\Ninja\ninja.exe`
4. `where ninja`

> 注意路径是 `Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja`，不是 `Common7\IDE\Common\...`（后者不存在，写错会静默回退到 PATH）。

### Qt5（`QT_KIT`）
1. 命令行 `--qt <dir>`
2. 环境变量 `QTSCRCPY_QT_DIR`
3. 环境变量 `ENV_QT_PATH`（沿用 `ci/` 脚本的约定）
4. 依次扫描 `L:\workspace\qt`、`D:\workspace\qt`、`C:\Qt`、`D:\Qt`、`%USERPROFILE%\Qt`
   - 先试根目录本身，再试 `根\<版本>\msvc*_64`，最后试 `根\<版本>\msvc*`

**合法 kit 的判定**：同时存在 `<kit>\bin\qmake.exe` 和 `<kit>\lib\cmake\Qt5\Qt5Config.cmake`。
所以 `--qt L:\workspace\qt\5.15.2` 这种"版本目录"也能被识别（脚本会下钻进 `msvc2019_64`）。

## 实际调用的 cmake

```
cmake --no-warn-unused-cli -S <repo> -B <build-dir> -G Ninja
      -DCMAKE_MAKE_PROGRAM=<ninja.exe>
      -DCMAKE_BUILD_TYPE=<Debug|Release|RelWithDebInfo|MinSizeRel>
      -DCMAKE_PREFIX_PATH=<kit>\lib\cmake
      -DQt5_DIR=<kit>\lib\cmake\Qt5
```

两个 Qt 变量都要传，原因不同：

- `CMAKE_PREFIX_PATH` 指向 `<kit>\lib\cmake`（**不是 kit 本身**）—— `QtScrcpyCore/CMakeLists.txt` 里 `find_package(QT NAMES Qt6 Qt5 ...)` 靠它定位；这也和 `.vscode/settings.json` 里的写法一致。
- `Qt5_DIR` —— 让 `find_package(Qt5 ...)` 直接命中，避免 `CMakeCache.txt` 里的旧值在 `--qt` 切换后仍然生效。
- 两个都传会让 CMake 报 "Manually-specified variables were not used"，所以带 `--no-warn-unused-cli`。

## 移植到新机器

按需改脚本里的硬编码回退项（都在 `:find_cmake` / `:find_ninja` / `:find_qt` 三个子过程里）：

| 现象 | 改法 |
|---|---|
| 新机器 Qt 不在 `L:\workspace\qt` 等 5 个扫描根里 | 加一行 `call :scan_qt_root "<新根>"`，或直接用 `--qt` / 设 `QTSCRCPY_QT_DIR` |
| 只有 MinGW 版 Qt | 不支持。必须 `msvc*_64` kit（MSVC 与 MinGW 的 Qt ABI 不兼容） |
| CMake 在别处 | 设 `QTSCRCPY_CMAKE`，或在 `:find_cmake` 里加一行 `call :cmake_try "<路径>"` |
| 只想用 PATH 上的工具 | 直接设 `QTSCRCPY_CMAKE` / `QTSCRCPY_NINJA` 覆盖，脚本优先用它们 |
| 32 位环境 | 脚本硬编码 x64：`vcvars64.bat` + `output/x64/`。改 x86 要同时换 `vcvars32.bat` 和 kit |

也可以选择完全不设环境变量，把新机器的路径写进脚本的候选列表 —— 这是本机当前的用法（编辑器配置只写一份在 `.vscode/`，脚本自带一份探测）。

## 验证脚本仍然可用

```bash
# 从零编一次，证明不依赖编辑器残留
scripts/build_win.bat Debug --build-dir build-standalone --fresh
rm -rf build-standalone

# 退出码是否正确传递
scripts/build_win.bat BadArg            ; echo $?   # 期望 2
```
