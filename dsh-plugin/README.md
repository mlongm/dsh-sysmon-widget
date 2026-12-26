# dsh-sysmon-widget

把原生系统监视器悬浮窗包装成的自包含 DSH 插件。

## 安装

在 DSH 插件管理器中添加安装 URL，或：

```powershell
dsh plugin --profile desktop add "https://github.com/mlongm/dsh-sysmon-widget/releases/download/v2.0.0/dsh-sysmon-widget-2.0.0.tgz"
```

插件包自带 Windows 原生程序、只读 CPU 温度 helper 与 LibreHardwareMonitor 程序集（`bin/`）。首次加载时会复制到 `%LOCALAPPDATA%\Programs\SystemMonitorWidget`，随后启动悬浮窗。

```text
/sysmon show
/sysmon hide
/sysmon toggle
/sysmon status
/sysmon auth
/sysmon quit
```

插件加载时自动启动悬浮窗；卸载/停用插件会向窗口发送退出请求，并停止其传感器 helper。

默认可执行文件：

```text
%LOCALAPPDATA%\Programs\SystemMonitorWidget\SystemMonitorWidget.exe
```

可在插件配置的 `executablePath` 覆盖。授权分为「临时授权 / 永久授权 / 拒绝」三选一，详见 `docs/DETAIL.md`。
