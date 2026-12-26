# qtscrcpy-cli 命令参考

## 全局选项

| 选项              | 说明                                                         |
| ----------------- | ------------------------------------------------------------ |
| `--json`          | 以 JSON 输出（每条一行），便于脚本处理；可放在命令前或命令后 |
| `-h`, `--help`    | 显示帮助（接在命令后无效，会报 unknown option）              |
| `-v`, `--version` | 显示 CLI 版本与协议版本                                      |

## 退出码

| 码  | 含义                                                                   |
| --- | ---------------------------------------------------------------------- |
| 0   | 成功                                                                   |
| 1   | 命令执行失败（服务端返回 `ok:false`，或 `status <serial>` 未找到设备） |
| 2   | 用法错误（未知命令、缺少必需参数、未知选项）                           |
| 3   | 连接不上主程序（未运行 / 不是同一用户 / 主程序已退出）                 |

## 命令详解

### `ping`

无参数。用于确认 IPC 可用。

`data` 字段：`version`(协议版本)、`appVersion`、`pid`、`logFile`。

```
$ qtscrcpy-cli ping
QtScrcpy 正在运行：版本 0.0.0，pid 108628
日志文件：D:/workspace/QtScrcpy/output/x64/Debug/logs/qtscrcpy-20260929.log
```

### `devices` / `status [<serial>]`

两者后端行为一致（都执行 `adb devices -l`），`status` 支持按 serial 过滤。

- 无参数：返回全部设备
- `<serial>`：只返回该设备；无匹配时人类可读模式报错并返回退出码 1，`--json` 返回 `{"devices":[]}`

`data.devices[]` 字段：

| 字段                                            | 说明                                                                        |
| ----------------------------------------------- | --------------------------------------------------------------------------- |
| `serial`                                        | 设备序列号（USB 序列号，或 `ip:port`）                                      |
| `adbState`                                      | `adb devices` 报告的状态：`device` / `unauthorized` / `offline` / `unknown` |
| `nickname`                                      | QtScrcpy 里给该设备设置的昵称（默认 `Phone`）                               |
| `model` / `product` / `device` / `transport_id` | 来自 `adb devices -l`，视设备而定，可能不存在                               |
| `stream`                                        | 投屏运行状态对象，见下                                                      |

`stream` 字段：

| 字段        | 说明                                                           |
| ----------- | -------------------------------------------------------------- |
| `state`     | `idle`（未投屏）/ `connecting`（已发起、尚无结果）/ `streaming` |
| `streaming` | 布尔，等价于 `state == "streaming"`                            |
| `size`      | 视频尺寸 `宽x高`，仅 `streaming` 时存在                        |
| `fps`       | 最近一次上报的帧率，仅 `streaming` 时存在（设备画面静止时会很低） |
| `bitRate`   | 投屏码率，仅 `streaming` 时存在                                |

> `--no-wait` 之后会有一段 `connecting` 窗口（典型 1s 量级），此时 `size` / `fps` / `bitRate` 都还不会出现。

```
$ qtscrcpy-cli devices
SERIAL                  ADB             投屏      分辨率          FPS   备注
192.168.31.88:5555      device          投屏中     720x480      4     Phone iPA2475
```

### `log`

| 选项                   | 说明                                                                |
| ---------------------- | ------------------------------------------------------------------- |
| `-n`, `--tail <count>` | 读取最近 N 条，默认 200。`-n 0` 表示只要历史之外的实时日志          |
| `--level <level>`      | 只输出 **>=** 该级别：`debug` / `info` / `warn` / `error` / `fatal` |
| `-f`, `--follow`       | 持续跟踪新日志，Ctrl+C 退出                                         |
| `--file`               | 只输出日志文件路径，不拉取日志内容                                  |

`data` 字段：`file`（当前日志文件路径）、`entries[]`（每项含 `time` / `level` / `msg`）。

日志文件：`<exe 所在目录>/logs/qtscrcpy-<yyyyMMdd>.log`，按天滚动；主程序退出后仍可用 `tail -f` 查看。

### `start <serial>`

| 选项                   | 说明                                     |
| ---------------------- | ---------------------------------------- |
| `--max-size <n>`       | 分辨率上限，0 表示原始                   |
| `--bit-rate <bps>`     | 码率                                     |
| `--max-fps <n>`        | 帧率上限，0 表示不限制                   |
| `--lock-orientation <n>` | 锁定方向 `0` / `90` / `180` / `270`，`-1` 表示不锁定 |
| `--codec-options <str>` | 编码器参数，如 `profile=1,level=2`      |
| `--codec-name <str>`   | 指定 H.264 编码器名称                    |
| `--push-file-path <dir>` | 文件推送目录，必须以 `/` 结尾          |
| `--server-remote-path <path>` | 设备端 server 路径（默认 `/data/local/tmp/scrcpy-server.jar`） |
| `--log-level <level>`  | **设备端 server** 日志级别 verbose/debug/info/warn/error |
| `--no-reverse` / `--reverse` | 是否使用 `adb reverse`            |
| `--close-screen` / `--no-close-screen` | 启动后自动息屏          |
| `--stay-awake` / `--no-stay-awake` | 保持设备唤醒                |
| `--not-display` / `--display` | 不显示画面（仅后台录制）。**必须搭配 `--record`** |
| `--record` / `--no-record` | 录制到文件                          |
| `--record-path <dir>`  | 录制保存目录                             |
| `--record-format <mp4\|mkv>` | 录制格式                           |
| `--render-expired-frames` / `--no-render-expired-frames` | 渲染过期帧 |
| `--game-script <file>` | 游戏按键映射脚本文件名                   |
| `--timeout <sec>`      | 等待连接成功的秒数，默认 20              |
| `--no-wait`            | 立即返回，不等待连接结果                 |

**参数三态：** 布尔项只写其中一个（或都不写）。都不写时**不下发该字段**，主程序沿用 UI / `config.ini` 的当前值；数值项同理（没传就用 UI 的值，而不是 CLI 内置默认值）。

`data` 字段：`serial`、`state`、`size`（`size` 仅在 `state=streaming` 时存在）。

失败分支：

| 错误信息 | 含义 |
|---|---|
| `device already registered: <serial>` | 该 serial 已在主程序设备表里，先 `stop` |
| `start failed: <serial> (...)` | 创建或启动失败，或上次会话未完全退出；先 `stop` 再重试 |
| `device connect failed: <serial>` | 异步连接阶段失败（权限、编码器、`--not-display` 未配 `--record` 等），原因看 `log` |
| `connect timeout (Ns): <serial>` | 等待超时，主程序已自动 `stop` |

### `stop <serial>`

`data`：`serial`、`stopped`。设备未连接时返回错误。

### `latency <serial>`

查询键鼠/控制消息的分段时延，并通过设备端回环测量控制通道 RTT。

| 选项                | 说明                                   |
| ------------------- | -------------------------------------- |
| `--probes <n>`      | 设备侧回环探测次数，默认 10（0 表示只读统计） |
| `--timeout-ms <ms>` | 单次回环探测超时，默认 2000            |

`data` 结构（耗时单位均为毫秒）：

```json
{
  "serial": "192.168.31.89:5555",
  "host": {
    "traced": 10,
    "samples": 10,
    "stages": {
      "guiToEnqueue":   { "count": 10, "avgMs": 0.006, "p50Ms": 0.004, "p95Ms": 0.017, "p99Ms": 0.017, "maxMs": 0.017 },
      "queueWait":      { "count": 10, "avgMs": 0.244, "p50Ms": 0.093, "p95Ms": 0.984, "p99Ms": 0.984, "maxMs": 0.984 },
      "serializeWrite": { "count": 10, "avgMs": 0.090, "p50Ms": 0.078, "p95Ms": 0.182, "p99Ms": 0.182, "maxMs": 0.182 },
      "total":          { "count": 10, "avgMs": 0.340, "p50Ms": 0.174, "p95Ms": 1.071, "p99Ms": 1.071, "maxMs": 1.071 }
    }
  },
  "loopback": {
    "requested": 10,
    "received": 10,
    "lost": 0,
    "timeoutMs": 2000,
    "rtt": { "count": 10, "avgMs": 19.404, "p50Ms": 20.318, "p95Ms": 28.467, "p99Ms": 28.467, "maxMs": 28.467 }
  }
}
```

- `host` 统计最近 1024 条真实键鼠输入产生的控制消息（`traced` 是累计条数）；回环探测不经过 scrcpy 控制通道、不计入 `host`。
- 设备侧回环走 `mouse-cursor` 通道的只读 PING/PONG 桩（`android-mouse-cursor` 的 `CURSOR_FLAG_PING`）：不动指针、不读写剪贴板，设备端在接收线程原样回 `{"type":"pong","seq":N}`。需要安装同步更新的 `android-mouse-cursor` APK；旧版 APK 会把 PING 当心跳忽略，表现为超时失败。
- 探测失败（mouse-cursor 通道未建立 / 旧版 APK 无应答）时返回错误并以退出码 1 结束。

### `connect <地址>` / `disconnect [<地址>]`

`connect` 地址格式 `ip:port`（等价 `adb connect`）。
`disconnect` 不带地址表示断开全部无线设备（`adb disconnect`）。

`data`：`stdout`、`stderr`、`success`。

### `tcpip [<serial>] [<端口>]`

等价 `adb tcpip <port>`，默认端口 5555。不传 serial 时对唯一设备生效。

### `adb [--serial <serial>] -- <参数...>`

透传任意 adb 命令。`--` 之后的内容原样作为 adb 参数（不加 `--` 时所有位置参数也会被当作 adb 参数）。

```
$ qtscrcpy-cli adb --serial 192.168.31.88:5555 -- shell getprop ro.product.model
iPA2475
```

`data`：`stdout`、`stderr`、`success`。

## IPC 协议（供自写客户端参考）

- 传输：`QLocalSocket` 连接具名管道 `QtScrcpy-<USERNAME>`（Windows 为 `\\.\pipe\QtScrcpy-<USERNAME>`）
- 编码：JSON Lines，每行一个 UTF-8 JSON 对象，以 `\n` 结束

请求：

```json
{ "v": 1, "id": 1, "cmd": "status", "args": { "serial": "192.168.31.88:5555" } }
```

响应：

```json
{"v":1,"id":1,"ok":true,"cmd":"status","data":{"devices":[]}}
{"v":1,"id":1,"ok":false,"cmd":"status","error":"..."}
```

事件推送（`log -f` 订阅后由服务端主动下发）：

```json
{
  "v": 1,
  "event": "log",
  "ok": true,
  "data": { "time": "02:51:36.374", "level": "debug", "msg": "..." }
}
```

约定：服务端**不会**主动断开连接，由客户端在拿到响应后自行关闭。
