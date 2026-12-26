# dsh-sysmon-widget v2.0.1

面向 DeepSeek Harness 的 Windows 原生系统监视器悬浮窗。本版把 DSH 插件包移动到标准的 `plugins/dsh-sysmon-widget` 子目录，方便插件市场识别 `dsh.bundle`；同时补充商店图标、截图清单与中文说明。

## 功能

- 横向悬浮条：CPU 温度、CPU 占用率、内存占用率、显卡温度、显卡占用率。
- 图标、数字、进度条和曲线使用连续的绿 → 琥珀 → 暗红渐变。
- 鼠标悬停在任意指标上：最近 60 秒折线图、时间轴、刻度、当前 / 最低 / 平均 / 最高值。
- 左键拖动位置；单击托盘图标或按 `Ctrl+Alt+M` 显示 / 隐藏；右键菜单可置顶、开机启动、更改授权和退出。
- DSH 命令：`/sysmon show|hide|toggle|status|auth|quit`。
- 插件自带原生程序、只读 CPU 传感器 helper 和 LibreHardwareMonitor 程序集，首次加载自动安装到 `%LOCALAPPDATA%\Programs\SystemMonitorWidget`。

## CPU 温度授权

- **临时授权**：仅本次悬浮窗进程有效；需要一次 UAC，退出或重启后失效。
- **永久授权**：首次一次 UAC，为当前用户注册按需计划任务；以后不弹 UAC，可在 `/sysmon auth` 中撤销。
- **拒绝**：不加载传感器驱动，CPU 温度显示 `--`，其他四项照常。

CPU 封装温度通过 LibreHardwareMonitor 0.9.3 的只读 CPU `Package` 传感器读取。提权 helper 随悬浮窗结束而退出；不联网、不写硬件。

## 安装

```powershell
dsh plugin --profile desktop add "https://github.com/mlongm/dsh-sysmon-widget/releases/download/v2.0.1/dsh-sysmon-widget-2.0.1.tgz"
```

也可以下载 `dsh-sysmon-widget-2.0.1.tgz`，在 DSH 插件管理器中添加这个 tarball。

## 校验

`SHA256SUMS.txt` 给出发布 tarball 的 SHA-256：

```text
26b671d262106ed73b3ec7a91ad143610190d190f597b68ca1f2e45492ee037a  dsh-sysmon-widget-2.0.1.tgz
```

## 许可

- 本项目代码：MIT
- LibreHardwareMonitorLib 0.9.3（随包）：MPL-2.0，未修改；来源与许可见 `THIRD_PARTY_NOTICES.md`
- NVIDIA `nvml.dll`：运行时使用系统 NVIDIA 驱动，不随包分发
