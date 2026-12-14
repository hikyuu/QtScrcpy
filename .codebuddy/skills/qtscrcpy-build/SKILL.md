---
name: qtscrcpy-build
description: "Use when 需要编译/构建 QtScrcpy —— 尤其是脱离 VS Code、在纯命令行或其它终端里编译时。涵盖：查工具链依赖（MSVC/CMake/Ninja/Qt5）、跑 scripts/build_win.bat、切 Debug/Release、全量重建、windeployqt 部署、定位产物 output/x64/<Config>。Keywords: 编译, 构建, build, build_win.bat, cmake, ninja, MSVC, vcvars64, Qt5, windeployqt, --fresh, --deploy, --run, LNK1104, exit 127, 找不到 cmake, 产物路径, 增量编译。不适用: 修改 CMakeLists 或源码、Linux/macOS 构建（见 ci/linux、ci/mac）、打发布包（见 ci/win/publish_for_win.bat）。"
argument-hint: "[配置，例如 Debug / Release --deploy / --fresh / Debug --run]"
---

# 编译 QtScrcpy（独立于编辑器）

## 这个 skill 产出什么

一条**不依赖 `.vscode/` 设置**的可重复编译命令，加上一个可验证的产物路径。

## 何时使用

- 想在纯命令行、别的终端或 CI 里编译，不开编辑器
- 编辑器里编得过、命令行里编不过（`exit 127`、找不到 cmake / ninja / Qt）
- 要 Release 产物、要全量重建、要部署 Qt 运行时
- 编译完想立刻启动验证

## 关键约束（先看这两条，能省掉大半排查时间）

1. **产物不在 `build/`，在 `output/x64/<Config>/`** —— `RUNTIME_OUTPUT_DIRECTORY` 写死在 `QtScrcpy/CMakeLists.txt` 里。
2. **运行时的 cwd 必须是 `output/x64/<Config>/`** —— `main.cpp` 用 `QTSCRCPY_ADB_PATH=../../../QtScrcpy/...` 这类相对路径找 adb / scrcpy-server / keymap / config。cwd 错了程序能起来但找不到设备。

## 标准流程

### 第 1 步：用脚本，不要手敲 cmake

```bash
scripts/build_win.bat Debug
```

脚本自己做完四件事：探测工具链 → `call vcvars64.bat` 拿到 MSVC 环境 → configure（Ninja）→ 编译。
默认复用 `build/`（与编辑器共用中间产物，增量秒编）。

### 第 2 步：按需加参数

| 参数 | 用途 |
|---|---|
| `Release` / `RelWithDebInfo` / `MinSizeRel` | 切配置，默认 `Debug` |
| `--qt <dir>` | 指定 Qt；kit 目录、版本目录、版本目录的父目录都能识别 |
| `--build-dir <dir>` | 换构建目录，避免和编辑器的 `build/` 互相踩 |
| `--fresh` | 删掉构建目录后全量重配 —— 怀疑缓存脏时用 |
| `--deploy` | 构建后跑 `windeployqt --compiler-runtime` |
| `--run` | `pushd` 到产物目录再启动，规避上面第 2 条 cwd 坑 |
| `--no-kill` | 保留正在运行的 QtScrcpy（默认会先 `taskkill`，避免链接失败） |
| `-j <N>` | 并行任务数 |

参数可叠加，例如 `scripts/build_win.bat Release --deploy --run`。

### 第 3 步：看退出码，不要只看有没有报错文字

| 码 | 含义 | 码 | 含义 |
|---|---|---|---|
| 0 | 成功 | 6 | 找不到 MSVC |
| 2 | 参数错误 | 10 | cmake configure 失败 |
| 3 | 找不到 Qt5 | 11 | 编译/链接失败 |
| 4 | 找不到 cmake.exe | 12 | windeployqt 失败 |
| 5 | 找不到 ninja.exe | 13 | `--fresh` 未能清空构建目录 |

脚本会自动打印探测到的 MSVC / CMake / Ninja / Qt 路径，出错时先看这段。

### 第 4 步：验证

```bash
ls -l output/x64/Debug/QtScrcpy.exe    # 时间戳应是刚刚
scripts/build_win.bat Debug --run      # 起得来 + 能列出设备，说明 cwd 正确
```

## 环境依赖（本机实测值）

| 依赖 | 本机实际值 | 谁提供 |
|---|---|---|
| MSVC | VS2022 Community（cl 14.44，x64） | 脚本调 `vcvars64.bat` |
| CMake | `L:\workspace\qt\Tools\CMake_64\bin\cmake.exe` | 脚本探测 |
| Ninja | `%VSROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe` | 脚本探测 |
| Qt5 | `L:\workspace\qt\5.15.2\msvc2019_64`（Qt 5.15.2） | 脚本探测 |
| FFmpeg / adb / scrcpy-server | 仓库内 `QtScrcpy/QtScrcpyCore/src/third_party/` | 无需外部依赖 |

前四项原本只写在 `.vscode/` 里（`cmake.cmakePath`、`cmake.generator`、`cmake.configureSettings` 的 `CMAKE_PREFIX_PATH` / `Qt5_DIR`），**离开编辑器就全部失效** —— 这正是脚本存在的理由。

探测顺序、环境变量覆盖方式、换机器怎么改见 [references/toolchain.md](./references/toolchain.md)。

## 资源占用（实测，全量 64 个编译单元）

| 指标 | 实测值 |
|---|---|
| 全量构建耗时 | 22.8 s |
| `cl.exe` 并发峰值 | 14 个（= Ninja 默认并行度 = 逻辑核 12 + 2） |
| `cl.exe` 合计峰值内存 | 0.98 GB（单进程峰值 177 MB） |
| 系统可用内存下降 | 约 1 GB |
| 构建后残留 | 无 `cl` / `ninja` / `cmake` / `link` |

结论：**本项目规模下不会内存溢出**，余量约 10 倍。脚本不限制 `-j`（沿用 Ninja 默认值，保留速度），`-j` 就是逃生阀：机器内存紧张，或以后编译单元变重（引入 boost、大模板展开）时显式传 `-j 6` 之类。

有两个**故意常驻、不会自己退出**的 MSVC 进程，合计约 100 MB，属设计如此，不要手动杀：

- `mspdbsrv.exe` —— PDB 服务器，供后续构建复用（杀了下次构建会重建）
- `vctip.exe` —— MSVC 遥测

构建前那个 `taskkill /f` 不会留下脏东西（已实测）：`scrcpy-server` 随客户端 socket 断开自行退出，设备端 `ps` 里没有残留；`adb forward --list` 为空；只留下本来就常驻的 `adb` server。

## 常见坑

1. **VS Code 的 `build QtScrcpy` task 曾经报 `exit 127`**：它在 bash 终端里跑 `L:\workspace\...`（反斜杠）。该 task 现已改为 `cmd.exe /d /c "${workspaceFolder}\scripts\build_win.bat Debug"`（显式指定 shell）。自己写 task 时注意：bash 里必须用 `/l/workspace/...`。
2. **`LNK1104: 无法打开文件 ...\QtScrcpy.exe`**：exe 还在运行。脚本默认会 `taskkill`；手敲 cmake 时得自己先杀。
3. **脚本文件名不能是 `build-*.bat`**：`.gitignore` 里有 `build-*` 规则会把它吃掉（用 `git check-ignore -v <file>` 验证）。所以脚本放在 `scripts/` 下叫 `build_win.bat`。
4. **`--fresh` 只删构建目录，不动 `output/`**：产物目录里的 Qt / FFmpeg DLL 是部署出来的运行时，别顺手删。
5. **Release 不要和 Debug 共用一个 build 目录**：Ninja 是单配置生成器，`CMAKE_BUILD_TYPE` 来回切会导致全量重编。用 `--build-dir` 分开。
6. **脚本传 `--no-warn-unused-cli` 是有意的**：同时传 `CMAKE_PREFIX_PATH`（`find_package(QT NAMES Qt6 Qt5)` 要用）和 `Qt5_DIR`（让 `find_package(Qt5 ...)` 直接命中、不被缓存旧值覆盖），不加这个参数 CMake 会刷 "Manually-specified variables were not used"，纯噪声。
7. **换了 Qt 路径但行为古怪**：`Qt5_DIR` 会残留在 `CMakeCache.txt` 里，`--fresh` 一下。
8. **单文件改错导致的编译失败不要归咎于脚本**：脚本只是透传 ninja 输出，报错行号指向的就是源码本身。
9. **`--fresh` 可能静默不生效**：`rmdir /s /q` 对被占用的文件只做"尽力删除"，**而且仍然返回退出码 0**（已实测确认）。脚本会在删除后复查目录，遇到残留就以退出码 13 大声失败；若你手敲 `rmdir`，必须自己再确认一次目录真的没了，否则会在半残留目录里 reconfigure —— 那是"假的全量重建"，比直接报错更难排查。

## 完成检查

- 退出码为 0，且 `output/x64/<Config>/QtScrcpy.exe` 存在、时间戳是刚编译的
- 需要"证明不依赖编辑器"时，用 `--build-dir <临时目录> --fresh` 从零编一次，再删掉临时目录
- `--run` 能起来并列出设备（这条同时验证了 cwd 正确）

## 何时不要用这个 skill

- 要改 `CMakeLists.txt` / 加源文件 → 直接改 `QtScrcpy/CMakeLists.txt`，本 skill 只讲怎么编
- Linux / macOS 构建 → `ci/linux/build_for_linux.sh`、`ci/mac/build_for_mac.sh`
- 只想看运行中的设备 / 日志 / 启停投屏 → 用 `qtscrcpy-cli` skill
- 要出发布包（zip/安装包）→ `ci/win/publish_for_win.bat`
