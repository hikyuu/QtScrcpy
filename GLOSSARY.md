# Glossary

本文件记录架构评审里被命名/澄清过的领域概念。新增或改名的深模块应先在这里登记，再动代码。

## KeyMap（键位表模块）

解析后的游戏键位脚本，以及把它从 JSON 解析出来的入口。一个 KeyMap 值包含节点存储、按类型查询与按输入查询的索引。

- 入口：`KeyMap::parse(const QString &json)` → `KeyMap::ParseResult`
- 元数据入口：`KeyMap::parseMetadata(const QString &json)` → `ScriptMetadata{moba, packages}`（只读顶层元数据，不解析节点；packages 兼容字符串数组或单个字符串）
- MOBA 判定：`KeyMap::moba()` 为唯一判定（顶层 `"moba": true` 或存在 `mobaWheel`/`mobaAttack` 节点）；`KeyMap::packages()` 供自动切换 `AutoScriptCoordinator` 使用
- 形状：值类型（`Q_GADGET`，不继承 `QObject`），C++11，无 `std::optional`
- 持有者：`InputConvertGame` 按值持有唯一一份，经 `InputConvertBase::keyMap()` → `Controller` → `Device` 暴露只读指针；`ui/maskwidget` 持 `const KeyMap*`（仅由 UI 经 `Device::keyMap()` 取得，`keyMapChanged` 时失效），`InputConvertMoba`、`MobaWheelToggleMode` 只经 `GameInputContext` 查询读取
- 错误语义：结构错误（JSON 语法、缺 `switchKey`、`mouseMoveMap` 无效）整份拒绝且不改动旧值；单节点格式错误跳过该节点并记入 `warnings`
- 重载语义：重新解析出新值后整体替换，不累积旧节点

## TouchManager（触摸注入模块）

把输入转换侧的按键语义映射为 Android 触摸事件（pointer id、按下/移动/抬起）的深模块，slot 表、代际号（generation）、坐标换算与事件构造都在其 implementation 内。

- 入口（handle 接口）：`begin(key, pos) -> TouchHandle`、`move(h, pos)`、`end(h, pos)`、`endActive(h)`、`isActive(h)`、`handleForKey(key)`、`releaseAll()`、`updateSize()`
- seam：`TouchSink::injectTouch(id, action, position, pressure)`；生产实现 `ControllerTouchSink`（拼 `CMT_INJECT_TOUCH` ControlMsg），测试实现 `RecordingTouchSink`（`QtScrcpy/tests/tst_touchinjection.cpp`）
- 不再暴露裸 ID 接口（原 `TouchInjectorAdapter` 已删除），`TouchManager` 不依赖 `Controller`
- 释放语义：释放仍按下的 slot 前必先补发 UP；`releaseAll()`/释放后旧 handle 失效

## GameInputContext（游戏输入共享状态）

`InputConvertGame` 与内部协作者（`InputConvertMoba`、`MobaWheelToggleMode`）共享的状态与操作集合，取代互相 `friend`：转盘状态、拖拽状态与共享资源（KeyMap / TouchManager / loopTimer / 回调）只有这一个所有者。连点与暂停 token 已移入 `AttackGesture`。

- 持有者：`InputConvertGame` 按值持有 `m_context`，以引用传给协作者构造
- 边界：协作者只能经 context 的窄方法访问状态；`InputConvertGame` 的公开 interface 仍只是 `InputConvertBase` 事件入口

## AttackGesture（普攻/连点手势模块）

`InputConvertGame` 与 `InputConvertMoba` 共享的普攻/连点手势深模块，取代原分散在三处的状态。连点循环（key 集合、代际 token、活动句柄、调度）、技能/点击暂停 token、MOBA 普攻（按住、三目标、方位拖动、修饰键）只有这一个所有者。

- 入口（意图）：`startBurst/stopBurst`、`beginSkillInteraction/endSkillInteraction/clearSkillInteraction`、`pressAttack/pressDirection/moveAttack/release`、`cancelAll()`、`pending()`
- seam：构造注入 `TouchManager*` 与 `Scheduler`（生产 `QTimer::singleShot`，测试用确定性假时钟）；测试 `QtScrcpy/tests/tst_attackgesture.cpp`
- 释放语义：释放仍按下的触摸前必先补发 UP 再失效句柄/token；`cancelAll()` 一次完成全部停止与清理（`stopAllInteractions` 只调它）

## CursorState（光标状态模块）

光标语义（隐藏 / LOL 样式 / 普攻状态 / Ctrl 状态 / 最近归一化坐标）的唯一所有者；`Mouse` 与 `InputConvertGame` 不再各存一份布尔。

- 入口：`onMouseMove/onHideCursorChanged/onCursorStyleChanged/onAttackCursorChanged/onCtrlCursorChanged` → `CursorFrame`
- seam：`CursorHost`（生产 `QtWindowCursorHost` 等价 `QApplication::activeWindow() != nullptr`，测试 `FakeCursorHost`）
- 协议纯函数：`mouseprotocol::encodeCursorFlags/encodeCursorPacket/parseForegroundLine/extractForegroundPackages`（`QtScrcpyCore/src/device/mouse/mouseprotocol.*`）
- 不变量：隐藏时移动不更新最近坐标也不下发；关闭 LOL 样式同时清 attack 与 Ctrl；LOL 下恢复光标保留最近位置，否则回中心
- 范围：`InputConvertGame` 内的 `QCursor`/`ClipCursor`/override cursor 等 OS 调用仍留在原处

## 窗口模式（`ui/windowgeometry`）

`VideoForm` 的窗口尺寸策略：`WindowMode::{Normal, ShortSide1080}` + `WindowGeometry::displaySize(frameSize, mode, availableScreenSize)` 纯函数（QtCore-only）。

- 持有者：`VideoForm` 持有唯一 `m_windowMode` 并独占几何计算与 `Config::setRect` 保存
- 触发：`Dialog` 只通知模式（`setWindowMode` / `applyStartupGeometry`），MOBA 判定读 `KeyMap::moba()`
- 测试：`QtScrcpy/tests/tst_windowgeometry.cpp`

## AutoScriptCoordinator（自动脚本协调模块）

前台应用包名 → 键位脚本自动切换的策略模块（QtCore-only，不依赖 QWidget）：防抖 generation、每设备当前脚本/自动开关映射状态、候选保持（当前脚本仍在候选则保留，否则按文件名第一个）、离开游戏关闭自动开启的映射。

- 入口：`onForegroundPackageChanged`、`onDebounceElapsed`、`onScriptAppliedManually`、`removeDevice`、`scanScripts`
- seam：注入 `Scheduler` 与 `CatalogLoader`；`Dialog` 通过 `Callbacks` 执行 `updateScript/setGameMapEnabled/同步选中/日志`
- 元数据：目录扫描经 `KeyMap::parseMetadata(json).packages`；测试 `QtScrcpy/tests/tst_autoscript.cpp`

## CLI 命令表（`cli/clicommands`）

client 与 server 共用的唯一 CLI 协议定义：命令名、选项（长/短/取反形式、类型、JSON 键、默认值、说明）、`start` 选项到 `DeviceParams` 的映射（`StartBinding`）、协议常量 / 事件名 / 日志级别词表、请求/响应/事件 JSON 键。QtCore-only，可独立单测。

- 入口：`cli::commands()` / `findCommand` / `parseArgs` / `buildRequestArgs` / `validateRequestArgs` / `validateProtocolVersion` / `formatUsage` / `declaredDefault` / `intArg` / `boolArg` / `stringArg`
- 约束：改动命令、默认值、JSON 键、帮助文案或 `start` 映射只改这里；`parseArgs` 选项查找限定在当前命令内，`validateRequestArgs` 拒绝未知键与跨命令键（`ping --follow` 报错）；服务端校验协议版本 `v`
- UI seam：`CliUiAdapter::buildDeviceParams`（生产由 `Dialog` 实现，测试用 fake）；`CliController` 不依赖具体 `Dialog`
- 兼容：与旧 client/server 的 wire 格式保持兼容（`tst_clicommands.cpp` 断言）

## CLI seam（`cli/cliseams` + `cli/cliadapters`）

`CliController` 的可注入依赖接口集合（C++11 抽象类）：`CliTransport`（请求回调/回复/事件/订阅）、`CliAdbExecutor`（adb 执行与结果/超时 kill）、`CliDeviceGateway`（设备查询/连接/断开）、`CliLogTail`（尾部日志与增补订阅）、`CliConfigSource`。

- 生产实现：`cli/cliadapters.cpp` 包装 `CliServer` / `AdbProcess` / `IDeviceManage` / `LogBus` / `Config`，`CliController(CliUiAdapter*, QObject*)` 内部创建
- 测试实现：`QtScrcpy/tests/tst_clicontroller.cpp` 的 fake，经 `CliController(const cli::CliControllerDeps&, CliUiAdapter*, QObject*)` 注入，QtCore-only 单测
- 纯逻辑：`CliController::parseAdbDevices`、`collectDevices`、`buildStreamObject` 可独立调用

## CliDeviceRuntime（设备运行态）

CLI 视图里按 serial 聚合的设备运行态唯一所有者：`{streamState, size, bitRate, fps}`，取代原 `m_streamStates/m_streamSizes/m_streamBitRates` 三个 QMap 与 `CliStateCache` 浅单例（已删除）。

- 入口：`CliDeviceRuntime::instance()`、`setFps/fps`、`setStreamState/streamState`、`setStreamSize/streamSize`、`setBitRate/bitRate`、`clear(serial)`、`clearAll()`
- 写方：`CliController`（stream 状态/码率/尺寸）、`VideoForm::updateFPS`（帧率）
- 清理：设备断开/连接失败只走 `clear(serial)` 一个入口

## 遮罩层（`ui/maskwidget`）

键位脚本按键位置的可视化遮罩，属于 UI 表现层，由 `VideoForm` 拥有并懒创建（首次 `toggleMask()`），`ToolForm` 的遮罩按钮只调 `VideoForm::toggleMask()`。

- 触发：不再经过 core 的 `keyboard(void*)` / `void*` widget 强转；core 不持有 `MaskWidget`
- 失效：`Device::keyMapChanged()`（脚本重载/转换器重建）、设备销毁、`VideoForm` 关闭或析构时立即隐藏并释放遮罩
- 范围：光标隐藏/指针样式/攻击光标的语义状态已归 `CursorState`（见下）；`InputConvertGame` 内的 `QCursor`/`ClipCursor`/override cursor 等 OS 调用仍留在原处
