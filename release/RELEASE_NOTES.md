# dsh-sysmon-widget v2.2.0

本次更新修正了 Token/s 的显示口径，移除了 DSH 任务指标，并增强了 CPU 温度读取的稳定性。主窗口现在是 7 项指标。

## Token/s 改为瞬时速度

- v2.1.0 显示的是会话累计解码平均 `decodeTokens ÷ decodeMs`，所以长时间停留在近似值，看起来不够实时。
- v2.2.0 改为监听 DSH 的 `agent/assistant-stream`：实时累计正文 `text-delta`、推理 `reasoning-delta` 与工具调用 `tool-call-delta` 的字符增量，按 DSH tokenMeter 同款 `4 字符 ≈ 1 Token` 启发式换算，再取最近 2 秒窗口的每秒输出量。
- Host 每 0.5 秒发布一次；主窗口与最近 60 秒悬停曲线每秒刷新。该数值在生成时明显起伏，生成结束或停顿后回到 `0.0`，不再显示会话累计平均。
- 固定金色 `#FBBF24`，数字不渐变；悬停仍显示最近 60 秒吞吐曲线、当前 / 最低 / 平均 / 最高。
- 这是从实际流式增量得到的瞬时估算，不是模型计费的精确 Token 数；多个会话同时输出时跟随最近产生增量的会话。

## 移除 DSH 任务

- 主窗口删除紫色的 DSH 任务图标，布局由 8 项收窄为 7 项。
- 插件删除后台任务轮询、进度汇总与数据桥任务字段；不再访问 `sessions.list()`、`jobs.list()` 或读取任务输出。
- 悬停窗口不再有任务列表，保持固定高度。

## CPU 温度稳定性

针对 CPU 温度有时有、有时显示 `--` 的问题，补充了三层容错：

- helper 的单次读取异常不再直接结束进程，而是重建 LibreHardwareMonitor CPU 传感器实例后继续采样；短暂读不到有效值时沿用最近一次有效温度最多 15 秒。
- 原生窗口把共享内存新鲜度期限由 5 秒放宽到 10 秒；采样缺失时继续显示最近有效温度最多 45 秒，单个或连续几个采样空窗不再造成 `--` 闪烁。
- 永久授权下窗口每 8 秒检查一次；持续无有效温度时通过现有按需计划任务自动重启 helper。helper 连续 30 秒无法读取时会主动退出，等待计划任务重新初始化。

实测模拟 helper 被停止 6 秒期间，窗口继续显示上次有效温度；停止结束后计划任务自动拉起新的 helper，并恢复实时温度更新。未授权或主动拒绝仍按原设计显示 `--`，不会绕过授权。

## 其他指标

- CPU 温度、CPU 占用率、内存占用率、显卡温度、显卡占用率保持连续绿 → 琥珀 → 暗红渐变。
- DeepSeek 账户充值余额保持固定青色 `#22D3EE`，每 60 秒刷新；悬停显示赠送余额与登录状态。
- 拖拽、托盘、`Ctrl+Alt+M`、右键菜单、`/sysmon` 命令、开机启动与临时 / 永久 / 拒绝三选一授权保持不变。

## 安装 / 升级

```powershell
dsh plugin --profile desktop remove dsh-sysmon-widget
dsh plugin --profile desktop add "https://github.com/mlongm/dsh-sysmon-widget/releases/download/v2.2.0/dsh-sysmon-widget-2.2.0.tgz"
```

也可以在 DSH 插件管理器中移除此插件后，再添加新的 `dsh-sysmon-widget-2.2.0.tgz`。插件首次加载会自动更新安装目录中的原生窗口、只读 helper 与 LibreHardwareMonitor 程序集。

## 校验

```text
2f0d8cb44aefac3118afc0f74428954e595e32f53c8645d40320d38b1d2a837d  dsh-sysmon-widget-2.2.0.tgz
```

## 许可

- 本项目代码：MIT
- LibreHardwareMonitorLib 0.9.3（随包）：MPL-2.0，未修改；来源与许可见 `THIRD_PARTY_NOTICES.md`
- NVIDIA `nvml.dll`：运行时使用系统 NVIDIA 驱动，不随包分发
