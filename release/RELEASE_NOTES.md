# dsh-sysmon-widget v2.3.0

本次升级带来原生外观设置界面、右键 / 托盘菜单入口，以及按日 / 月 / 年展示的 Token 消耗柱形图；同时保留 v2.2.0 的瞬时 Token 速度和 CPU 温度稳定性修复。

## 新增：外观设置

- 右键悬停窗或托盘图标的菜单新增 **「外观设置…」**；DSH 命令新增 `/sysmon appearance`。
- 原生自绘外观面板可调：
  - **透明度**：`40%–100%`，每 5% 一档，实时预览；主悬浮窗与悬停卡片同时应用。
  - **大小**：`70%–150%`，每 5% 一档；窗口、圆角、图标、字体、悬停卡片整体等比缩放，并自动适配屏幕工作区。
  - **背景色**：深蓝（默认）、午夜黑、石墨灰、墨绿、暗紫、藏青、酒红、深棕共 8 种深色预设；悬停背景、边框、图表底色与温度计图标镂空同步变化。
  - **恢复默认**：100% / 100% / 深蓝。
- 所有设置立即生效并自动保存到 `HKCU\Software\SystemMonitorWidget` 的 `Opacity`、`SizePercent`、`BgColor`；授权对话框保持固定高对比度。
- 实测：透明度 50% 时窗口 alpha 为 128；大小 80% 时窗口从 1092×108 缩放为 872×86；背景色切换后主窗口、悬停图表与设置面板同步更新，重启后保持。

## 新增：Token 消耗柱形图（日 / 月 / 年）

- 鼠标悬停 Token/s **不再显示最近 60 秒时间曲线**，改为显示历史总 Token 消耗量柱形图。
- 统计口径：DSH 会话日志中 Provider 报告的 `inputTokens + cacheReadTokens + cacheWriteTokens + outputTokens`；按本机本地时间归入对应日期。
- 三种视图：
  - **按日**：最近 30 天，默认视图。
  - **按月**：最近 12 个月。
  - **按年**：最近 5 年。
- 切换入口：右键 / 托盘菜单新增 **「Token 统计」** 子菜单（按日 / 按月 / 按年，当前项带勾选），或 DSH 命令 `/sysmon token day|month|year`；选择写入 `TokenPeriod` 并持久化。
- 卡片顶部显示日 / 月 / 年金色页签、当前区间合计；柱子固定金色，无时间曲线。
- Host 插件通过 `sessionQuery` 枚举全部持久会话，冷会话从 `inheritedEventCount` 之后解析；对 `assistant/message` / `assistant/attempt` 的 usage 按 turn / step 替换槽去重；活动会话增量读取。Fork / 子会话继承的父历史不重复计入。
- 实测读取到 2026-12 月约 18.4 亿总 Token，最近五天柱形图和月 / 年聚合与桥接数据一致；运行中生成新步骤后，当日、当月、当年数值会增量增长。
- 柱形图是 Provider 报告的 Token 消耗总量，不是平台账单金额；若重命名 / 删除旧会话，本次运行缓存保留已统计量，重启后仅统计仍存在的会话。

## 保留：瞬时 Token/s

- 主窗口 Token/s 仍监听 `agent/assistant-stream` 的正文、推理和工具参数增量，按 2 秒滑动窗口估算瞬时速度，每 0.5 秒发布；生成停止后回到 `0.0`。
- 固定金色 `#FBBF24`；瞬时速度估算与柱形图使用的 Provider 报告 Token 是两种不同口径。

## 保留：CPU 温度稳定性与其余指标

- CPU 温度 helper 读取异常时重建传感器并沿用有效期；原生窗口保留最近有效温度最多 45 秒，永久授权下每 8 秒检查并按需重启 helper。
- CPU / GPU / 内存五项继续使用连续绿 → 琥珀 → 暗红渐变；余额继续以固定青色每 60 秒刷新。
- 主窗口仍为 7 项指标，v2.2.0 已移除 DSH 任务。

## 安装 / 升级

```powershell
dsh plugin --profile desktop remove dsh-sysmon-widget
dsh plugin --profile desktop add "https://github.com/mlongm/dsh-sysmon-widget/releases/download/v2.3.0/dsh-sysmon-widget-2.3.0.tgz"
```

也可以在 DSH 插件管理器中移除旧版后添加新的 `dsh-sysmon-widget-2.3.0.tgz`。

## 校验

```text
e8902fca9851c54c5e4af4221e8326f588b1e0c8110ad0e0a526ba9c1fa7492c  dsh-sysmon-widget-2.3.0.tgz
```

## 许可

- 本项目代码：MIT
- LibreHardwareMonitorLib 0.9.3（随包）：MPL-2.0，未修改
- NVIDIA `nvml.dll`：运行时使用系统 NVIDIA 驱动，不随包分发
