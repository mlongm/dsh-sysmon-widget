# 系统监视器悬浮窗

原生 C++ 悬浮窗的 DSH 插件外壳。DSH 负责启动、停止、命令入口，并通过官方 Host 服务向窗口提供会话吞吐、账户余额与后台任务状态；窗口、传感器采集和曲线绘制由独立的 Win32 进程完成。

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

## 显示

主窗口固定为横向长条，共八个指标：CPU 温度、CPU 占用、内存占用、显卡温度、显卡占用、Token/s、余额、DSH任务。

前五项：图标、大数字、进度条和曲线统一按百分比从绿色经琥珀色平滑过渡到暗红；未授权/无数据显示中性灰。

- **Token/s**：当前活跃（最近产生事件）会话的输出吞吐，读取 `sessionProjections` 的 `sessionStats`，当前值等于 `decodeTokens / decodeMs`，与 DSH 输入区底栏相同的会话累计解码平均口径。固定金色 `#FBBF24`，无渐变；悬停显示最近 60 秒吞吐曲线、当前值、最低/平均/最高。
- **余额**：调用 `deepseekAccount.getBalance` 读取当前登录 DeepSeek 账户的充值钱包与赠送钱包，每 60 秒刷新。主窗口显示充值余额，固定青色 `#22D3EE`；悬停显示充值余额、正数赠送余额、登录状态。未登录、失败或不可用显示 `--` 与说明，不把失败显示为零。
- **DSH任务**：遍历所有活动会话的 `jobs.list(sessionId)`，并与无主任务合并去重，统计 `running`、`stopping` 两个状态。固定紫色 `#A78BFA`，无渐变；悬停显示自适应高度的任务列表，每行最多显示一个任务的标签和当前进度：优先 `progress`，其次 `detail`，再回退到最近一行任务输出；均无时显示「运行中 · 等待进度上报」。列表最多显示 18 行，超出时提示还有多少个；不修改或停止任务。

CPU/GPU、内存五项悬停显示最近 60 秒曲线，包含时间轴、刻度、当前值、最低/平均/最高。所有曲线仅存悬浮窗内存环形缓冲，不写盘。

## DSH 数据桥

Host 插件每秒读取上述服务快照并写入 `%LOCALAPPDATA%\Programs\SystemMonitorWidget\dsh-metrics.txt`（`DSHM1` 简单键值文本，任务行以制表符分隔）；原生窗口每秒读取，超过 15 秒未刷新即视为不可用。插件卸载或停用时清理该文件。余额查询通过 DSH 官方账户服务进行，插件不读取、打印或保存账户凭据；不会把余额数字或任务内容发送到其他服务。

## 依赖

插件自带 `bin/SystemMonitorWidget.exe`、`bin/SensorBridge.exe`、`bin/LibreHardwareMonitorLib.dll`，首次加载时自动复制到 `%LOCALAPPDATA%\Programs\SystemMonitorWidget\`。可在插件配置中用 `executablePath` 指向其他安装位置。

发布包来源：<https://github.com/mlongm/dsh-sysmon-widget>。本项目代码采用 MIT；LibreHardwareMonitorLib 0.9.3 采用 MPL-2.0，详见 `THIRD_PARTY_NOTICES.md`。
