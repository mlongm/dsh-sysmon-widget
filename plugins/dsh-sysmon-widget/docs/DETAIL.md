# 系统监视器悬浮窗

原生 C++ 悬浮窗的 DSH 插件外壳。DSH 负责启动、停止、命令入口，并通过官方 Host 服务向窗口提供当前会话瞬时 Token 速度与账户余额状态；窗口、传感器采集和曲线绘制由独立的 Win32 进程完成。

## 命令

- `/sysmon show`：显示并唤醒悬浮窗
- `/sysmon hide`：隐藏到托盘
- `/sysmon toggle`：显示或隐藏
- `/sysmon status`：查看是否正在运行
- `/sysmon auth`：重新打开「临时授权 / 永久授权 / 拒绝」选择面板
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

- **Token/s（瞬时）**：监听 `agent/assistant-stream` 的 `text-delta`、`reasoning-delta`、`tool-call-delta`，按实时到达的字符增量除以 4 估算 Token（与 DSH tokenMeter 的启发式一致），在最近 2 秒滑动窗口内除以实际经过时间，得到瞬时每秒 Token 数。Host 每 0.5 秒发布一次；窗口每秒采样到内存历史环形缓冲。固定金色 `#FBBF24`，无渐变；悬停显示最近 60 秒瞬时速度曲线、当前值、最低/平均/最高。生成结束或停顿后瞬时值下降并回到 `0.0`；这不代表模型计费 Token 精确值，也不再是 DSH 底栏的会话累计解码平均。
- **余额**：调用 `deepseekAccount.getBalance` 读取当前登录 DeepSeek 账户的充值钱包与赠送钱包，每 60 秒刷新。主窗口显示充值余额，固定青色 `#22D3EE`；悬停显示充值余额、正数赠送余额、登录状态。未登录、失败或不可用显示 `--` 与说明，不把失败显示为零。

CPU/GPU、内存五项悬停显示最近 60 秒曲线，包含时间轴、刻度、当前值、最低/平均/最高。所有曲线仅存悬浮窗内存环形缓冲，不写盘。

## DSH 数据桥

Host 插件每 0.5 秒把瞬时 Token/s 与余额状态写入 `%LOCALAPPDATA%\Programs\SystemMonitorWidget\dsh-metrics.txt`（`DSHM2` 简单键值文本）；原生窗口每秒读取，超过 15 秒未刷新即视为不可用。插件卸载或停用时清理该文件。余额查询通过 DSH 官方账户服务进行，插件不读取、打印或保存账户凭据；不会把余额数字发送到其他服务。v2.2.0 起不再订阅或显示 DSH 后台任务。

## 依赖

插件自带 `bin/SystemMonitorWidget.exe`、`bin/SensorBridge.exe`、`bin/LibreHardwareMonitorLib.dll`，首次加载时自动复制到 `%LOCALAPPDATA%\Programs\SystemMonitorWidget\`。可在插件配置中用 `executablePath` 指向其他安装位置。

发布包来源：<https://github.com/mlongm/dsh-sysmon-widget>。本项目代码采用 MIT；LibreHardwareMonitorLib 0.9.3 采用 MPL-2.0，详见 `THIRD_PARTY_NOTICES.md`。
