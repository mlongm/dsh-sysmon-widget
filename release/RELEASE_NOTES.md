# dsh-sysmon-widget v2.1.0

本次更新把系统监视器从「系统硬件监控」扩展为同时显示 DSH 自身运行状态的八指标悬浮窗。原有五项监控保持不变，在主窗口后面新增 **Token/s、余额、DSH任务** 三项；新指标的数字和图标使用固定颜色，不做数值渐变。

## 新增指标

### Token/s：当前会话吞吐

- 读取 DSH 官方 `sessionProjections` 的 `sessionStats`，口径与 DSH 底栏一致：`decodeTokens ÷ decodeMs`。
- 取当前活跃（最近产生事件）的会话数据，每秒刷新一次。
- 主窗口显示固定金色 `#FBBF24`，例如 `257`；悬停显示最近 60 秒吞吐曲线、当前值、最低 / 平均 / 最高，曲线也为金色。
- 与 DSH 底栏相同，这是会话累计解码平均速度，随完成的步骤更新，并非逐 token 脉冲；多个会话同时运行时跟随最近产生活动的会话。

### 余额：DeepSeek 账户

- 调用 DSH 官方 `deepseekAccount.getBalance` 读取当前登录账户的钱包；每 60 秒刷新一次。
- 主窗口显示充值钱包余额，例如 `¥10.47`，数字固定青色 `#22D3EE`。
- 悬停显示充值余额、正整数赠送余额、已登录状态和刷新说明。
- 未登录、查询失败或无账户服务时显示 `--` 与对应说明，不会把失败显示为零余额。插件不读取、打印或保存凭据。

### DSH任务：全部会话后台任务

- 通过 DSH 官方会话与后台任务服务汇总全部活动会话的 `running` / `stopping` 任务，按任务 ID 去重。
- 主窗口显示任务数，例如 `2`，数字固定紫色 `#A78BFA`。
- 悬停列出每个进行中任务的标签与当前进度：优先任务的 `progress`，其次 `detail`，再回退到最近一行实际输出；未上报时显示「运行中 · 等待进度上报」。
- 悬浮卡片随任务数量自动加高，最多显示 18 行，超出时提示剩余数量。仅读取状态，不停止或修改任务。

## 原有功能保持不变

- CPU 温度、CPU 占用率、内存占用率、显卡温度、显卡占用率五项继续使用绿 → 琥珀 → 暗红的连续渐变色阶。
- CPU 封装温度继续需要用户三选一授权：临时授权 / 永久授权 / 拒绝；未授权显示 `--`，其他指标正常。
- 悬停 CPU / GPU / 内存仍显示各自最近 60 秒曲线、刻度与最低 / 平均 / 最高。
- 拖拽、托盘、`Ctrl+Alt+M`、右键菜单、`/sysmon` 命令、开机启动和自动停止 helper 均保留。

## 权限与数据流

- DSH Host 插件只读访问官方会话投影、后台任务列表和 DeepSeek 账户钱包服务。
- 插件每秒把最新快照写入 `%LOCALAPPDATA%\Programs\SystemMonitorWidget\dsh-metrics.txt`，原生窗口每秒读取一次；插件卸载或停用会清理该桥接文件。
- 系统监控与 CPU 温度 helper 的读取范围未扩大；只有余额查询会通过 DSH 官方账户服务联网，每 60 秒一次。

## 安装 / 升级

```powershell
dsh plugin --profile desktop remove dsh-sysmon-widget
dsh plugin --profile desktop add "https://github.com/mlongm/dsh-sysmon-widget/releases/download/v2.1.0/dsh-sysmon-widget-2.1.0.tgz"
```

也可以在 DSH 插件管理器中移除此插件后，再添加新的 `dsh-sysmon-widget-2.1.0.tgz`。插件首次加载会自动更新安装目录中的原生 `SystemMonitorWidget.exe`、只读 `SensorBridge.exe` 和 LibreHardwareMonitor 程序集。

## 校验

```text
f2a49bb44cbdde9304eba90180910e2b8e55a2b5bf9d6e35291d757929642b1b  dsh-sysmon-widget-2.1.0.tgz
```

## 许可

- 本项目代码：MIT
- LibreHardwareMonitorLib 0.9.3（随包）：MPL-2.0，未修改；来源与许可见 `THIRD_PARTY_NOTICES.md`
- NVIDIA `nvml.dll`：运行时使用系统 NVIDIA 驱动，不随包分发
