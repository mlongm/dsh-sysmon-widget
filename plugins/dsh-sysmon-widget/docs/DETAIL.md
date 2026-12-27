# 系统监视器悬浮窗

原生 C++ 悬浮窗的 DSH 插件外壳。DSH 负责启动、停止、命令入口，并通过官方 Host 服务向窗口提供当前会话瞬时 Token 速度、账户余额状态与日 / 月 / 年 Token 消耗聚合；窗口、传感器采集和图表绘制由独立的 Win32 进程完成。

## 命令

- `/sysmon show`：显示并唤醒悬浮窗
- `/sysmon hide`：隐藏到托盘
- `/sysmon toggle`：显示或隐藏
- `/sysmon status`：查看是否正在运行
- `/sysmon auth`：重新打开「临时授权 / 永久授权 / 拒绝」选择面板
- `/sysmon appearance`：打开外观设置（透明度 / 大小 / 背景色）
- `/sysmon token day|month|year`：切换 Token 消耗柱形图周期
- `/sysmon quit`：退出悬浮窗（停止传感器 helper）

插件加载时默认自动启动悬浮窗；可在 DSH 的插件管理页关闭本插件，或修改本插件配置的 `autoStart`。

## 授权

- **临时授权**：仅本次悬浮窗进程有效，需要一次 UAC，退出后失效，下次会再次询问。
- **永久授权**：首次一次 UAC 后，为当前用户注册按需启动的计划任务；以后启动悬浮窗不再弹 UAC。可在 `/sysmon auth` 中撤销。
- **拒绝**：不加载传感器驱动、不创建计划任务；CPU 温度显示 `--`，其他四项指标正常。

真实 CPU 温度由 LibreHardwareMonitor 的只读传感器接口读取（CPU Package），由最小化提权 helper 写入本机共享内存；helper 不联网、不写硬件。Windows 自带 ACPI 热区在部分主板不是真实封装温度，因此本版本不再把 ACPI 热区当作 CPU 温度显示。

### CPU 温度稳定性

- helper 读取异常时关闭并重建 LibreHardwareMonitor 的 CPU 实例后继续采样；短暂读不到有效值时沿用最近有效温度最多 15 秒。
- 原生窗口把共享内存的有效期限放宽到 10 秒；采样缺失时继续显示最近有效温度最多 45 秒，避免单次更新抖动造成 `--` 闪烁。
- 永久授权下，窗口每 8 秒检查一次；持续没有有效样本时再次触发按需计划任务启动 helper。helper 连续 30 秒无法读取会返回失败并退出，让下一次计划任务重新初始化传感器。
- 只有未授权、明确拒绝、硬件无传感器，或 helper 停止超过 45 秒保持期时才显示 `--`。

## 显示

主窗口固定为横向长条，共七个指标：CPU 温度、CPU 占用、内存占用、显卡温度、显卡占用、Token/s、余额。

前五项：图标、大数字、进度条和曲线统一按百分比从绿色经琥珀色平滑过渡到暗红；未授权/无数据显示中性灰。

- **Token/s（瞬时）**：监听 `agent/assistant-stream` 的 `text-delta`、`reasoning-delta`、`tool-call-delta`，按实时到达的字符增量除以 4 估算 Token（与 DSH tokenMeter 的启发式一致），在最近 2 秒滑动窗口内除以实际经过时间，得到瞬时每秒 Token 数。Host 每 0.5 秒发布一次。固定金色 `#FBBF24`，无渐变；生成结束或停顿后回到 `0.0`。主窗口不再保存 / 显示时间曲线。
- **Token 消耗柱形图（悬停 Token/s）**：使用 Provider 报告 Token 消耗总量，即 `inputTokens + cacheReadTokens + cacheWriteTokens + outputTokens`。支持按日（最近 30 天）、按月（最近 12 个月）、按年（最近 5 年）；卡片顶部有日 / 月 / 年页签和区间合计，固定金色柱形，无渐变。周期由右键 / 托盘菜单「Token 统计」子菜单或 `/sysmon token day|month|year` 选择并持久化到 `TokenPeriod`。
- **余额**：调用 `deepseekAccount.getBalance` 读取当前登录 DeepSeek 账户的充值钱包与赠送钱包，每 60 秒刷新。主窗口显示充值余额，固定青色 `#22D3EE`；悬停显示充值余额、正数赠送余额、登录状态。未登录、失败或不可用显示 `--` 与说明，不把失败显示为零。

CPU/GPU、内存五项悬停显示最近 60 秒曲线，包含时间轴、刻度、当前值、最低/平均/最高。这些曲线仅存悬浮窗内存环形缓冲，不写盘。

## 外观设置

右键 / 托盘的「外观设置…」或 `/sysmon appearance` 打开原生自绘面板；用固定系统 DPI 的原生字体绘制，不随悬浮窗尺寸变化而抖动：

- **透明度**：40%–100%，步进 5%；`SetLayeredWindowAttributes` 同时作用于主窗口与悬停窗口，修改即时生效并写入 `Opacity`。
- **大小**：70%–150%，步进 5%；字号、图标、窗口、圆角与悬停卡片整体缩放，并在屏幕工作区内重新居中贴合；写入 `SizePercent`。
- **背景色**：8 个深色预设（深蓝、午夜黑、石墨灰、墨绿、暗紫、藏青、酒红、深棕）；主背景、悬停背景、边框、图表底色与温度计图标镂空联动；写入 `BgColor`。
- **恢复默认**：重置为 100% / 100% / 深蓝。设置保存在 `HKCU\Software\SystemMonitorWidget`，点击「完成」或 `Esc` / `×` 关闭；授权面板不应用透明度和尺寸缩放。

## Token 历史聚合

- 启动时用 `ctx.sessionQuery.listSessions()` 枚举所有逻辑会话；冷会话用 `observeSession(id, {projectionMode:'none'})` 读取事件，活动会话用 `session.readEvents(from)` 增量追加。
- 每个会话维护 `nextIndex`、fork 继承起点与 `lastSlot`。从 `inheritedEventCount` 之后开始处理，排除 fork 继承前缀，避免把父会话历史重复计入。
- 对 `assistant/message` / `assistant/attempt` 提取 Provider usage；`assistant/message` 优先直接读取 `data.usage`，attempt 从 `data.stream` 最后一条 `usage` chunk 读取；`llm/retry-started` 清理替换槽，同 turn / step 相同 buckets 去重，不同 buckets 按差值计入。
- 每个事件的 total 按本机本地时区归入 `YYYY-MM-DD`、`YYYY-MM`、`YYYY` 三个内存 Map；原生悬停只取最近 30 天 / 12 个月 / 5 年。历史聚合在插件内存中，不额外写盘。
- `agent/assistant-stream` 结束帧触发 1 秒防抖增量刷新，同时每 5 分钟低频轮询，避免遗漏。会话历史被用户删除后已计入的消耗仍保留到本次插件卸载；重启后只统计当前仍存在的会话。

## DSH 数据桥

Host 插件每 0.5 秒把瞬时 Token/s、余额状态、历史状态和柱形图数据写入 `%LOCALAPPDATA%\Programs\SystemMonitorWidget\dsh-metrics.txt`（`DSHM3` 键值文本：`day=MM-DD\t总数`、`month=YYYY-MM\t总数`、`year=YYYY\t总数`）；原生窗口每秒读取，超过 15 秒未刷新即视为不可用。插件卸载或停用时清理该文件。余额查询通过 DSH 官方账户服务进行，插件不读取、打印或保存账户凭据；不会把余额数字发送到其他服务。不订阅或显示 DSH 后台任务。

## 依赖

插件自带 `bin/SystemMonitorWidget.exe`、`bin/SensorBridge.exe`、`bin/LibreHardwareMonitorLib.dll`，首次加载时自动复制到 `%LOCALAPPDATA%\Programs\SystemMonitorWidget\`。可在插件配置中用 `executablePath` 指向其他安装位置。

发布包来源：<https://github.com/mlongm/dsh-sysmon-widget>。本项目代码采用 MIT；LibreHardwareMonitorLib 0.9.3 采用 MPL-2.0，详见 `THIRD_PARTY_NOTICES.md`。
