# 系统监视器 · DSH 插件 + Windows 原生悬浮窗

这是一个小型 **DSH 插件 + 独立原生悬浮窗** 的监控工具：

- DSH 插件负责启动、停止、显隐和命令入口；
- 悬浮窗是独立的 C++ / Win32 原生进程，不把监控搬进 Electron；
- CPU 使用率、内存、NVIDIA GPU 使用率 / 温度直接读系统接口和 NVML；
- 真实 CPU 封装温度通过可选的提权只读传感器 helper（LibreHardwareMonitor）读取。
- 通过 DSH 官方 Host 服务读取当前会话的瞬时 Token 速度与 DeepSeek 账户余额。

![主界面](docs/preview-main.png)

![悬停历史曲线](docs/preview-hover.png)

![DeepSeek 账户余额](docs/preview-balance.png)

![授权三选一](docs/preview-auth.png)

## DSH 插件

插件包名：`dsh-sysmon-widget`，当前版本 **2.2.0**。

从 GitHub Release 安装：

```powershell
dsh plugin --profile desktop add "https://github.com/mlongm/dsh-sysmon-widget/releases/download/v2.2.0/dsh-sysmon-widget-2.2.0.tgz"
```

也可以在 DSH 的插件管理器中添加这个 tarball URL 或下载后的本地 tarball。插件首次加载时会把自带的 Windows 原生程序、传感器 helper 和 LibreHardwareMonitor 程序集安装到 `%LOCALAPPDATA%\Programs\SystemMonitorWidget`。

```text
/sysmon show      显示并启动悬浮窗
/sysmon hide      隐藏到托盘
/sysmon toggle    显示 / 隐藏
/sysmon status    查看运行状态
/sysmon auth      重新打开 CPU 温度授权三选一
/sysmon quit      退出悬浮窗并停止传感器 helper
```

插件加载时自动启动悬浮窗。插件停用或卸载时会发送退出请求。

插件通过 `%LOCALAPPDATA%\Programs\SystemMonitorWidget\SystemMonitorWidget.exe` 启动原生程序；可在插件配置中设置 `executablePath` 覆盖。

## 安装位置

```text
%LOCALAPPDATA%\Programs\SystemMonitorWidget\
  SystemMonitorWidget.exe           原生悬浮窗（C++）
  SensorBridge.exe                 只读提权 helper（.NET Framework 4.8）
  LibreHardwareMonitorLib.dll       LibreHardwareMonitor 0.9.3（MPL-2.0）
  dsh-metrics.txt                   插件 → 原生悬浮窗的临时本地状态桥（插件运行时存在）
  README.md
```

桌面快捷方式 `系统监视器.lnk` 指向这里的 exe。

> ⚠️ 如果把 exe 放在带 **Low Mandatory Level** 标签的目录（某些受限工作区），它会以低完整性启动：窗口本身能显示，但 `Shell_NotifyIconW` 托盘注册会被 Windows 拒绝。默认的 `%LOCALAPPDATA%\Programs\SystemMonitorWidget` 是普通用户目录，不受此影响。

## 使用

- **移动**：按住窗口任意位置拖动，位置写入当前用户设置。
- **隐藏 / 显示**：单击托盘图标、按 `Ctrl+Alt+M`，或用 `/sysmon hide|show`。
- **前五项监控**：CPU 温度、CPU 占用、内存占用、显卡温度、显卡占用；悬停显示最近 60 秒折线图、时间轴、刻度、当前值、最低 / 平均 / 最高。
- **Token/s（瞬时）**：监听 DSH 的 `agent/assistant-stream`，按实时到达的正文、推理和工具参数增量估算瞬时输出速度；取最近 2 秒滑动窗口的每秒 Token 数，每 0.5 秒发布、窗口每秒重绘。数字固定金色，悬停显示最近 60 秒瞬时吞吐曲线、当前 / 最低 / 平均 / 最高；生成结束后回到 `0.0`。该值不再使用会话累计平均，因此会随生成快慢和停顿真实起伏。
- **余额**：当前登录的 DeepSeek 账户充值钱包余额，每 60 秒通过 DSH 官方账户服务刷新；数字固定青色，悬停显示赠送余额、登录状态与刷新说明。未登录、未提供账户服务或查询失败显示 `--`，不会把失败显示成零余额。
- **右键菜单**：显示 / 隐藏、始终置顶、开机自动启动、CPU 温度授权、退出。
- **退出**：右键菜单或 `/sysmon quit`；托盘图标、全局热键、传感器 helper 都会一起清理。
- **重复打开**：再次启动只会唤出已有窗口，不会多开。

## CPU 温度授权三选一

首次启动、右键「CPU 温度授权」，或 `/sysmon auth` 会打开选择窗口：

| 选项 | 行为 |
| --- | --- |
| **临时授权** | 仅本次悬浮窗进程有效；需要一次 UAC，退出 / 重启后失效，下次再询问 |
| **永久授权** | 首次一次 UAC，注册当前用户的按需计划任务 `SystemMonitorWidgetSensor`（最高权限、无登录触发、仅手动按需启动）；以后启动悬浮窗不再弹 UAC |
| **拒绝** | 不加载传感器驱动、不创建任务；CPU 温度显示 `--` 和「未授权」，其他四项照常 |

永久授权的计划任务只启动 `SensorBridge.exe --run`，helper 检测到 `SystemMonitorWidget` 进程退出后自动结束。可通过 `/sysmon auth` 切换回临时 / 拒绝来撤销。

### CPU 温度稳定性

偶尔出现 `--` 通常来自两个瞬时路径：helper 的某次传感器刷新失败或太慢，或者 helper 意外退出后没有进程重新拉起。v2.2.0 新增了容错与自动恢复：

- helper 读取异常时会重建 LibreHardwareMonitor 的 CPU 传感器实例并继续采样；短暂读不到时沿用最近一次有效温度最多 15 秒。
- 原生窗口允许共享内存更新时间延长到 10 秒，并在缺失时保留最近有效读数最多 45 秒，不再因单个采样空窗闪烁为 `--`。
- 永久授权下窗口每隔 8 秒检查一次，持续无有效温度时通过按需计划任务自动重启 helper；helper 连续 30 秒无法读取会主动退出等待重启。临时授权不会静默提权重试。
- 只有未授权、主动拒绝、硬件不提供传感器，或 helper 停止超过保持期时才显示 `--`。

### 数据来源

| 指标 | 来源 |
| --- | --- |
| CPU 温度 | 授权后：LibreHardwareMonitor CPU `Package` 温度传感器 → 共享内存 → 悬浮窗；未授权：`--` |
| CPU 占用率 | `GetSystemTimes` 差分 |
| 内存占用率 | `GlobalMemoryStatusEx` 物理内存总量 / 可用量 |
| 显卡温度 | NVIDIA NVML `nvmlDeviceGetTemperature` |
| 显卡占用率 | NVIDIA NVML `nvmlDeviceGetUtilizationRates` |
| Token/s（瞬时） | DSH `agent/assistant-stream` 的 `text-delta` / `reasoning-delta` / `tool-call-delta`；按 DSH tokenMeter 同款 `4 字符 ≈ 1 Token` 启发式估算，2 秒滑动窗口每秒刷新 |
| 余额 | DSH `deepseekAccount` 官方服务 `getBalance`（当前登录 DeepSeek 账户）；每 60 秒刷新 |

GPU 数据通过系统已有 NVIDIA 驱动 `nvml.dll` 直接读取；不调用 `nvidia-smi`，不启动额外 GPU 进程。非 NVIDIA 或没有 NVML 时 GPU 两项显示 `--`。

### 连续颜色

不再使用绿 / 黄 / 红跳变阈值。图标、进度条、悬停曲线按百分比连续线性渐变：

- `0%` `#22C55E` 绿色
- `50%` `#EAB308` 琥珀黄
- `100%` `#7F1D1D` 暗红

CPU / GPU 占用率、内存占用率直接按 `0–100%` 映射；CPU / GPU 温度按 `30–100°C` 映射到 `0–100%`。未授权 / 无数据用中性灰。大数字使用同色系的轻微提亮色，避免暗红在深色背景上看不清；进度条和曲线仍体现连续渐变。

后两项 DSH 指标不使用渐变，数字和图标均为固定色：

- Token/s：金色 `#FBBF24`（悬停吞吐曲线也使用金色）
- 余额：青色 `#22D3EE`

后两项没有百分比进度条；无数据时显示 `--` 或中性灰。Token/s 是从模型实际流式输出增量得到的瞬时估算值：显示在生成时持续起伏、停止时归零，不再与 DSH 底栏的会话累计平均速度相同。由于 DSH 流协议不在每个 delta 上附带精确 Token 数，这里采用与 DSH 估算器一致的 4 字符≈1 Token 口径，数值属于瞬时估算而非计费 Token；多个会话同时流式输出时跟随最近产生输出增量的会话。

## 安全与资源

- **无遥测、无日志常驻、无后台 GUI 线程轮询**；窗口隐藏时停止采样和重绘，1 秒采样一次。系统监控本身不联网；只有余额读取会复用 DSH 官方账户服务的登录状态，每 60 秒查询一次 DeepSeek 账户钱包，插件不读取、打印或保存凭据。
- **不写硬件**：提权 helper 只调用 LibreHardwareMonitor 的温度读取接口；不调用超频、风扇、电压控制。
- **不留常驻服务**：临时授权只活一个 helper 进程；永久授权是计划任务按需启动 helper，没有登录触发，悬浮窗退出后 helper 自动退出。
- **退出清理**：移除托盘图标、注销热键、关闭 NVML、写停止事件并释放 GDI 对象。
- 在 Windows 11 + i5-13600K + RTX 4070 上实测（授权后，含已加载的驱动库）：悬浮窗工作集约 **34–38 MB**、私有约 **22–24 MB**；helper 工作集约 **36–39 MB**、私有约 **23–25 MB**。拒绝授权时 helper 不运行，只剩悬浮窗自身与 NVML。进程禁用了 IME，并使用自绘授权窗口，不额外加载输入法或 Direct2D。
- 只保存必要状态到 `HKCU\Software\SystemMonitorWidget`（`X`、`Y`、`Topmost`、`AuthMode`）；开机自动启动仍需手动勾选，才写 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\SystemMonitorWidget`。DSH 插件每 0.5 秒把瞬时 Token 速度与余额状态写入安装目录的临时 `dsh-metrics.txt` 供原生窗口读取，插件卸载或停用时删除该文件。Token/s 历史曲线只保存在悬浮窗内存环形缓冲中，不额外写盘。

## 构建

需要：Windows x64、MinGW-w64（`g++`、`windres`）、.NET Framework 4.x 的 `csc.exe`（Windows 自带）。不需要 .NET SDK、CMake 或 VS。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```

输出到 `dist\`：

- `SystemMonitorWidget.exe`
- `SensorBridge.exe`
- `LibreHardwareMonitorLib.dll`

`build.ps1` 会编译原生悬浮窗与 C# helper，并复制 LibreHardwareMonitor 程序集到 `dist\`。发布用的 DSH 包放在 `plugins\dsh-sysmon-widget\`，其中 `bin\` 是插件自包含的这三个二进制文件。

诊断自检（不需要界面，读取当前已有共享内存里的真实温度）：

```powershell
.\dist\SystemMonitorWidget.exe --dump-metrics "$env:TEMP\monitor.json"
Get-Content "$env:TEMP\monitor.json"
```

其他 CLI 控制：`--is-running`、`--show`、`--hide`、`--toggle`、`--auth`、`--quit`。

## 源码结构

```text
system-monitor-widget/
├─ src/main.cpp                 原生悬浮窗：采样、绘制、GDI、托盘、授权 UI
├─ src/SensorBridge.cs          提权只读 CPU 温度 helper（.NET Framework 4.8）
├─ vendor/LibreHardwareMonitor/ 固定版本 LHM 0.9.3 与 MPL-2.0 许可
├─ plugins/dsh-sysmon-widget/     DSH bundle：index.js、cordis.patch.yml、locale、icon、docs
├─ app.rc / app.manifest        原生资源
├─ assets/icon.ico              应用图标
├─ build.ps1                    一键构建
├─ dist/                        可分发产物
├─ docs/preview-*.png           界面预览
└─ README.md
```

## 手动清理（可选）

退出悬浮窗并停用 / 卸载 DSH 插件后：

```powershell
Remove-ItemProperty -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name 'SystemMonitorWidget' -ErrorAction SilentlyContinue
Remove-Item -Path 'HKCU:\Software\SystemMonitorWidget' -Recurse -ErrorAction SilentlyContinue
```

如已选过永久授权：先在右键菜单或 `/sysmon auth` 里选择「拒绝」以删除计划任务，再清理上面的设置项。
