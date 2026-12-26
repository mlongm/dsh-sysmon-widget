# dsh-sysmon-widget v2.0.0

首个公开版本：Windows 原生悬浮窗 + DSH 插件外壳。

## 功能

- 始终置顶的横向悬浮条：CPU 温度、CPU 占用率、内存占用率、显卡温度、显卡占用率。
- 图标、数字、进度条、曲线使用连续的绿 → 琥珀 → 暗红渐变。
- 鼠标悬停任意指标格：最近 60 秒折线图、时间轴、数值刻度、当前 / 最低 / 平均 / 最高。
- 左键拖动位置；单击托盘图标或 `Ctrl+Alt+M` 显示 / 隐藏；右键菜单可置顶、开机启动、更改授权、退出。
- DSH 插件命令：`/sysmon show|hide|toggle|status|auth|quit`。
- 首次自动安装自带原生程序，不依赖系统预装。

## CPU 温度授权

- **临时授权**：仅本次悬浮窗进程有效，一次 UAC，退出 / 重启后失效。
- **永久授权**：首次一次 UAC，为当前用户注册按需计划任务；以后不弹 UAC，可随时在 `/sysmon auth` 中撤销。
- **拒绝**：不加载传感器驱动，CPU 温度显示 `--`，其余四项正常。

CPU 封装温度通过 LibreHardwareMonitor 0.9.3 的只读 CPU `Package` 传感器读取；提权 helper 最小化、退出随悬浮窗结束。不联网、不写硬件。

## 安装

```powershell
dsh plugin --profile desktop add "https://github.com/mlongm/dsh-sysmon-widget/releases/download/v2.0.0/dsh-sysmon-widget-2.0.0.tgz"
```

也可以下载 `dsh-sysmon-widget-2.0.0.tgz`，在 DSH 插件管理器中添加该 tarball。

## 校验

`SHA256SUMS.txt` 给出发布 tarball 的 SHA-256：

```text
4312f43d9c40d2b34d01e7392d2912309755b2eb5c319130c2ce8b6fb1dad33d  dsh-sysmon-widget-2.0.0.tgz
```

## 许可

- 本项目代码：MIT
- LibreHardwareMonitorLib 0.9.3（随包）：MPL-2.0；未修改，来源与许可见 `THIRD_PARTY_NOTICES.md`
- NVIDIA `nvml.dll`：运行时使用系统 NVIDIA 驱动，不随包分发
