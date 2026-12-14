---
name: qtscrcpy-cli
description: "Use when 需要查询或控制正在运行的 QtScrcpy 主程序 —— 查看设备列表、adb/投屏连接状态、分辨率与帧率，读取或实时跟随主程序日志，或从命令行启动/停止投屏、无线连接设备、透传 adb 命令。Keywords: qtscrcpy-cli, cli 用法, 设备列表, 连接状态, 投屏状态, 日志查询, log -f, start/stop 投屏, adb 透传, 具名管道 QtScrcpy。不适用: 修改 QtScrcpy 源码、排查 IPC 实现本身。"
argument-hint: "[命令，例如 devices / status --json / log -f / start <serial>]"
---

# QtScrcpy CLI（qtscrcpy-cli）

## 这个 skill 产出什么

一张可信的"当前设备与投屏状态"快照、主程序侧日志，以及可重复执行的投屏启停操作 —— 全部走命令行，不需要点 UI。

## 何时使用

- 想知道"现在连着哪些设备 / 哪台在投屏 / 分辨率、FPS、码率是多少"
- 主程序最小化到托盘，看不到 UI 里的日志窗口
- 需要脚本化或由 Agent 启停投屏、无线连接设备
- 排查"投屏失败 / 设备掉线"时想拿到主程序侧的真实日志

## 前置条件（不满足会得到误导性报错）

1. 主程序 `QtScrcpy.exe` 正在运行，且与 CLI 是**同一个登录用户**（管道名 `QtScrcpy-<USERNAME>`）。
2. `qtscrcpy-cli.exe` 与 `QtScrcpy.exe` 在同一目录：`output/x64/Debug/`。
3. 工作目录必须是 `output/x64/Debug/`（主程序用相对路径找 adb / scrcpy-server / keymap / config）。
4. 单实例设计：不支持同时查询多个 QtScrcpy 实例。

## 标准流程

### 第 1 步：确认 IPC 可用

```bash
qtscrcpy-cli ping
```

返回版本、pid、日志文件路径。**报错就停下**，先看"常见坑"第 1 条，不要在管道不通的情况下继续发命令。

### 第 2 步：拿设备列表

```bash
qtscrcpy-cli devices              # 人读表格
qtscrcpy-cli status --json        # 脚本/Agent 解析
qtscrcpy-cli status <serial>      # 只看单台
```

表格列：`SERIAL / ADB / 投屏 / 分辨率 / FPS / 备注`。
传错 serial 时，人类可读模式报"未找到设备"并返回退出码 1，`--json` 返回 `{"devices":[]}`。

### 第 3 步：需要细节就读日志

```bash
qtscrcpy-cli log -n 200 --level warn   # 最近 200 条，只看 warn 及以上
qtscrcpy-cli log -f                    # 实时跟随，Ctrl+C 退出
qtscrcpy-cli log --file                # 只输出日志文件路径，交给 tail/编辑器看
```

### 第 4 步：需要操作就发命令

```bash
qtscrcpy-cli start <serial> --max-size 720     # 启动投屏（完整选项见 references/commands.md）
qtscrcpy-cli stop <serial>                     # 停止投屏
qtscrcpy-cli connect 192.168.31.66:5555        # adb connect
qtscrcpy-cli disconnect [<addr>]               # 不带地址 = 断开全部无线设备
qtscrcpy-cli tcpip [<serial>] [<port>]         # adb tcpip，默认 5555
qtscrcpy-cli adb --serial <serial> -- shell input keyevent 3
```

### 第 5 步：用状态复核，不要只看退出码

```bash
qtscrcpy-cli status <serial> --json
```

关注 `stream.state`：`idle` → `connecting` → `streaming`。
只有 `streaming=true` 且 `size` / `fps` 有值，才算真的投屏成功。

## 命令与 JSON 字段速查

完整参数表、JSON 结构、退出码与 IPC 协议见 [references/commands.md](./references/commands.md)。

## 常见坑

1. **`QLocalSocket::connectToServer: Invalid name` 几乎都是"主程序没在运行"**（管道不存在），不是名字写错了。先确认进程存在，再确认是同一个登录用户。
2. **`devices` 的 `ADB` 列只是 `adb devices` 的结果**：`unauthorized` / `offline` 会照实显示，但这类设备无法 `start`。
3. **`start` 的默认参数来自 UI / `config.ini`**（分辨率、码率、息屏、录制等），CLI 只覆盖显式传入的项。所以"没写 `--max-size`"≠"用 720"。
4. **`start` 默认阻塞等待连接结果**（默认 20s，`--timeout` 可调）。脚本里不想等就加 `--no-wait`，再自己轮询 `status`。
5. **`log -f` 会常驻**，必须由调用方终止（Ctrl+C 或 kill），不要放进会卡住的自动化流程。
6. **查询也要经过主程序**：主程序退出后管道消失，所有命令立刻开始报错。脚本里应先 `ping` 再动作。
7. 输出为 UTF-8 字节（CLI 已把控制台切到 UTF-8）。在非 UTF-8 终端里看中文可能乱码，但 `--json` 内容本身是正确 UTF-8。
8. **`start` 的布尔项是三态的**：只写 `--xxx` 或 `--no-xxx`；两个都不写就沿用 UI / `config.ini` 的值，不会被强制改成 `false`。反向写法有 `--no-reverse` / `--no-close-screen` / `--no-stay-awake` / `--display` / `--no-record` / `--no-render-expired-frames`。
9. **`--not-display` 必须搭配 `--record`**：核心会直接拒绝，主程序日志里是 `not display must be recorded`，`start` 返回失败。
10. **`start` 报 `start failed` 或 `device already registered` 时**：说明该 serial 已在主程序的设备注册表里。先 `stop <serial>` 再重试；仍失败就读 `log` 看主程序侧原因，不要反复重试。

## 完成检查

- `ping` 通过，且 `status --json` 能取到目标 serial
- 操作类命令执行后，用 `status --json` 复核到期望的 `stream.state` / `adbState`
- 若"没生效"，用 `log -n 200 --level warn` 取主程序侧原因，而不是反复重试

## 何时不要用这个 skill

- 主程序没跑、只想看设备连接情况 → 直接用仓库内置 adb：
  `"QtScrcpy/QtScrcpyCore/src/third_party/adb/win/adb.exe" devices -l`
- 要改 CLI 行为或排查 IPC 实现 → 读 `QtScrcpy/cli/` 源码，本 skill 只讲用法
