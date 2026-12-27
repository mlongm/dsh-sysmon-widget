# dsh-sysmon-widget

把原生系统监视器悬浮窗包装成的自包含 DSH 插件。

## 安装

在 DSH 插件管理器中添加安装 URL，或：

```powershell
dsh plugin --profile desktop add "https://github.com/mlongm/dsh-sysmon-widget/releases/download/v2.3.0/dsh-sysmon-widget-2.3.0.tgz"
```

插件包自带 Windows 原生程序、只读 CPU 温度 helper 与 LibreHardwareMonitor 程序集（`bin/`）。首次加载时会复制到 `%LOCALAPPDATA%\Programs\SystemMonitorWidget`，随后启动悬浮窗。

```text
/sysmon show
/sysmon hide
/sysmon toggle
/sysmon status
/sysmon auth
/sysmon appearance
/sysmon token day | month | year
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

后两项来自 DSH 官方 Host 服务，数字不渐变：

- **Token/s（瞬时）**：主窗口数字监听 `agent/assistant-stream`，将实时到达的正文、推理、工具参数增量按 DSH tokenMeter 同款 `4 字符 ≈ 1 Token` 启发式估算；取最近 2 秒窗口的每秒输出量，每 0.5 秒发布，停止生成后回到 `0.0`。固定金色。
- **Token 消耗柱形图**：悬停 Token/s 显示按日（最近 30 天）、按月（最近 12 个月）或按年（最近 5 年）的总 Token 消耗柱形图。插件用 `sessionQuery` 扫描全部会话日志，从 `assistant/message` / `assistant/attempt` 的 Provider usage 累加输入、缓存读 / 写、输出 Token，排除 fork 继承历史；运行中增量读取活动会话。右键 / 托盘菜单「Token 统计」或 `/sysmon token day|month|year` 切换周期。
- **余额**：当前登录的 DeepSeek 账户充值钱包余额，每 60 秒刷新一次；固定青色，悬停显示赠送余额和账户状态。

插件通过安装目录下的临时 `dsh-metrics.txt` 将瞬时 Token/s、余额状态和日 / 月 / 年 Token 消耗聚合传给原生窗口；卸载或停用插件时删除。余额查询复用官方账户服务，不读取、打印或保存凭据。

## 外观

右键 / 托盘的「外观设置…」或 `/sysmon appearance` 打开原生设置面板：透明度 40%–100%、大小 70%–150%、8 种深色背景色，实时预览并保存到当前用户注册表。

## CPU 温度稳定性

helper 读取异常时会重建 LibreHardwareMonitor 传感器并继续采样，短暂无读数时沿用最近有效值最多 15 秒。原生窗口在缺失时保留最近有效温度最多 45 秒；永久授权下每 8 秒检查一次，持续无有效温度时自动通过按需计划任务重启 helper。helper 连续 30 秒无法读取会退出等待重启。这样偶发的传感器空窗不会让数字闪烁为 `--`。

默认可执行文件：

```text
%LOCALAPPDATA%\Programs\SystemMonitorWidget\SystemMonitorWidget.exe
```

可在插件配置的 `executablePath` 覆盖。授权分为「临时授权 / 永久授权 / 拒绝」三选一，详见 `docs/DETAIL.md`。
