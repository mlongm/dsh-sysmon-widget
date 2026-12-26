# dsh-sysmon-widget

把原生系统监视器悬浮窗包装成的自包含 DSH 插件。

## 安装

在 DSH 插件管理器中添加安装 URL，或：

```powershell
dsh plugin --profile desktop add "https://github.com/mlongm/dsh-sysmon-widget/releases/download/v2.1.0/dsh-sysmon-widget-2.1.0.tgz"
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

## 指标

前五项为原生系统监控，图标、数字、进度条和曲线按数值连续渐变：

- CPU 温度（需要临时或永久授权）
- CPU 占用率
- 内存占用率
- 显卡温度
- 显卡占用率

后三项来自 DSH 官方 Host 服务，数字不渐变：

- **Token/s**：当前活跃会话的输出吞吐，口径同 DSH 底栏 `sessionStats.decodeTokens / decodeMs`；固定金色，悬停显示最近 60 秒吞吐曲线。
- **余额**：当前登录的 DeepSeek 账户充值钱包余额，每 60 秒刷新一次；固定青色，悬停显示赠送余额和账户状态。
- **DSH任务**：全部活动会话中 `running` / `stopping` 的后台任务数；固定紫色，悬停显示每个任务的标签与当前进度（`progress` / `detail` / 最近输出，缺失时显示等待上报）。

插件通过安装目录下的临时 `dsh-metrics.txt` 将上述 DSH 状态传给原生窗口；卸载或停用插件时删除。Token 吞吐与后台任务只读；插件不会停止或修改任何任务。余额查询复用官方账户服务，不读取、打印或保存凭据。

默认可执行文件：

```text
%LOCALAPPDATA%\Programs\SystemMonitorWidget\SystemMonitorWidget.exe
```

可在插件配置的 `executablePath` 覆盖。授权分为「临时授权 / 永久授权 / 拒绝」三选一，详见 `docs/DETAIL.md`。
