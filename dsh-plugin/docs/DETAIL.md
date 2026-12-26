# 系统监视器悬浮窗

原生 C++ 悬浮窗的 DSH 插件外壳。DSH 只负责启动、停止和命令入口，窗口、传感器采集和曲线绘制仍由独立的 Win32 进程完成。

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

真实 CPU 温度由 LibreHardwareMonitor 的只读传感器接口读取（CPU Package），由最小化提权 helper 写入本机共享内存；不联网、不写硬件。Windows 自带 ACPI 热区在部分主板不是真实封装温度，因此本版本不再把 ACPI 热区当作 CPU 温度显示。

## 显示

主窗口固定为横向长条：CPU 温度、CPU 占用、内存占用、显卡温度、显卡占用。图标、大数字、进度条和曲线统一按百分比从绿色经琥珀色平滑过渡到暗红；未授权/无数据显示中性灰。

鼠标悬停任意指标后，下面弹出该指标最近 60 秒折线图，包含时间轴、刻度、当前值、最低/平均/最高。曲线仅存内存环形缓冲，不写盘。

## 依赖

插件自带 `bin/SystemMonitorWidget.exe`、`bin/SensorBridge.exe`、`bin/LibreHardwareMonitorLib.dll`，首次加载时自动复制到 `%LOCALAPPDATA%\Programs\SystemMonitorWidget\`。可在插件配置中用 `executablePath` 指向其他安装位置。

发布包来源：<https://github.com/mlongm/dsh-sysmon-widget>。本项目代码采用 MIT；LibreHardwareMonitorLib 0.9.3 采用 MPL-2.0，详见 `THIRD_PARTY_NOTICES.md`。
