# QtScrcpy 项目规则

## 1. 构建：必须走 `qtscrcpy-build` skill

任何**编译 / 构建 / 重建 / 部署**类的请求，先读 `.github/skills/qtscrcpy-build/SKILL.md`，按其中的流程执行，不要自己手敲 `cmake` / `ninja` / `msbuild` 命令。

- 首选命令：`scripts/build_win.bat <Debug|Release|RelWithDebInfo|MinSizeRel> [--fresh] [--deploy] [--run]`
- 工具链探测、切配置、全量重建、windeployqt 部署、报错排查（`LNK1104`、`exit 127`、找不到 cmake/ninja/Qt）等细节，全部以该 skill 及其 `references/toolchain.md` 为准。
- 不适用：修改 `CMakeLists.txt` 或源码、Linux/macOS 构建、打发布包。

**两条硬约束（先记住，能省掉大半返工）：**

1. 产物不在 `build/`，在 `output/x64/<Config>/`。
2. 运行时的 cwd 必须是 `output/x64/<Config>/`（`main.cpp` 用 `QTSCRCPY_*_PATH=../../../...` 这类相对路径找 adb / scrcpy-server / keymap / config）。

## 2. 调试与验证：必须走 `qtscrcpy-cli` skill

任何**调试、验证、状态查询、冒烟测试**类的请求（设备列表、连接状态、分辨率/FPS/码率、主程序日志、启停投屏），先读 `.github/skills/qtscrcpy-cli/SKILL.md`，用 `qtscrcpy-cli` 获取事实，不要靠猜或只看 UI。

- 先 `qtscrcpy-cli ping` 确认 IPC 可用；报错就停下排查，不要在管道不通时继续发命令。
- 命令清单见 `.github/skills/qtscrcpy-cli/references/commands.md`。
- 前置条件：主程序 `QtScrcpy.exe` 正在运行、同登录用户、`qtscrcpy-cli.exe` 与它同目录、工作目录是 `output/x64/<Config>/`。
- 不适用：修改源码、排查 IPC 实现本身。

## 3. 工作顺序

改代码 / 修 bug / 加功能的标准闭环：

1. 改代码
2. **构建** → `qtscrcpy-build` skill（`scripts/build_win.bat Debug`）
3. 启动 `output/x64/<Config>/QtScrcpy.exe`（cwd 同上）
4. **验证** → `qtscrcpy-cli` skill（`ping` → `devices` / `status` → 必要时 `log -f`）

## 4. 其它约定

- 从 Agent 终端启动 `QtScrcpy.exe` 时，shell 退出后进程会被连带杀掉；排查“崩溃”前先 `tasklist` 确认。
- 本仓库保存时会自动格式化（clang-format / markdown 表格对齐），用字符串替换改文件前先读取真实文本。
