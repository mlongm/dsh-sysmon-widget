import { spawn, spawnSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, statSync } from 'node:fs';
import { homedir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

export const name = 'sysmon-widget';
const packageDir = dirname(fileURLToPath(import.meta.url));
const bundledDir = join(packageDir, 'bin');
const bundledFiles = ['SystemMonitorWidget.exe', 'SensorBridge.exe', 'LibreHardwareMonitorLib.dll'];

function installDirectory() {
  const localAppData = process.env.LOCALAPPDATA || join(homedir(), 'AppData', 'Local');
  return join(localAppData, 'Programs', 'SystemMonitorWidget');
}

function defaultExecutable() {
  return join(installDirectory(), 'SystemMonitorWidget.exe');
}

function ensureBundledInstalled() {
  const targetDir = installDirectory();
  mkdirSync(targetDir, { recursive: true });
  for (const fileName of bundledFiles) {
    const source = join(bundledDir, fileName);
    const target = join(targetDir, fileName);
    if (!existsSync(source)) continue;
    if (existsSync(target) && statSync(target).size === statSync(source).size) continue;
    try {
      copyFileSync(source, target);
    } catch (error) {
      // A running widget locks its exe. Keep the working copy until the next load/restart.
      if (!existsSync(target)) throw error;
    }
  }
  return defaultExecutable();
}

function resolveExecutable(config = {}) {
  const configured = typeof config.executablePath === 'string' && config.executablePath.trim() !== ''
    ? config.executablePath.trim()
    : null;
  if (configured !== null && existsSync(configured)) return configured;
  try {
    return ensureBundledInstalled();
  } catch {
    const fallback = defaultExecutable();
    return existsSync(fallback) ? fallback : configured ?? fallback;
  }
}

function runControl(executable, argument) {
  try {
    const result = spawnSync(executable, [argument], { windowsHide: true, timeout: 5000, stdio: 'ignore' });
    return { ok: !result.error && result.status === 0, status: result.status, error: result.error };
  } catch (error) {
    return { ok: false, error };
  }
}

function isRunning(executable) {
  return runControl(executable, '--is-running').ok;
}

function launch(executable, argument = null) {
  const args = argument === null ? [] : [argument];
  const child = spawn(executable, args, { detached: true, stdio: 'ignore', windowsHide: true });
  child.unref();
  return child;
}

function ensureStarted(executable) {
  if (!isRunning(executable)) launch(executable);
}

function statusText(executable) {
  if (!existsSync(executable)) {
    return `未找到系统监视器可执行文件：${executable}\n请重新运行安装步骤，或在本插件配置中设置 executablePath。`;
  }
  return isRunning(executable)
    ? `系统监视器正在运行。\n可执行文件：${executable}\n使用 /sysmon hide 隐藏，/sysmon auth 更改 CPU 温度授权。`
    : `系统监视器未运行。\n可执行文件：${executable}\n使用 /sysmon show 启动。`;
}

function helpText() {
  return [
    '系统监视器命令：',
    '/sysmon show | start   显示并启动悬浮窗',
    '/sysmon hide           隐藏到托盘',
    '/sysmon toggle         显示或隐藏',
    '/sysmon status         查看状态',
    '/sysmon auth           打开 CPU 温度授权三选一',
    '/sysmon quit | exit    退出悬浮窗并停止传感器 helper',
  ].join('\n');
}

function handleCommand(rawInput, execute) {
  const parts = String(rawInput ?? '').trim().toLowerCase().split(/\s+/).filter(Boolean);
  const action = parts[0] ?? 'status';
  if (action === 'help' || action === '?' || action === '--help') {
    return { kind: 'success', text: helpText() };
  }
  if (!existsSync(execute)) {
    return {
      kind: 'error',
      text: `未找到系统监视器：${execute}\n请确认已安装到 %LOCALAPPDATA%\\Programs\\SystemMonitorWidget，或在插件配置里设置 executablePath。`,
    };
  }
  if (action === 'status') return { kind: 'success', text: statusText(execute) };
  if (action === 'show' || action === 'start') {
    launch(execute);
    return { kind: 'success', text: '已显示系统监视器（若已运行则唤醒现有窗口）。' };
  }
  if (action === 'hide') {
    runControl(execute, '--hide');
    return { kind: 'success', text: '已隐藏系统监视器到托盘。可用 /sysmon show 再次显示。' };
  }
  if (action === 'toggle') {
    if (isRunning(execute)) runControl(execute, '--toggle');
    else launch(execute);
    return { kind: 'success', text: '已切换系统监视器显示状态。' };
  }
  if (action === 'auth' || action === 'authorize') {
    launch(execute, '--auth');
    return { kind: 'success', text: '已打开 CPU 温度授权选择（临时授权 / 永久授权 / 拒绝）。' };
  }
  if (action === 'quit' || action === 'exit') {
    runControl(execute, '--quit');
    return { kind: 'success', text: '已请求系统监视器退出。' };
  }
  return { kind: 'error', text: `未知子命令：${action}\n\n${helpText()}` };
}

export function apply(ctx, config = {}) {
  const executable = resolveExecutable(config);
  const autoStart = config.autoStart !== false;
  if (autoStart && existsSync(executable)) ensureStarted(executable);

  ctx.effect(() => {
    return () => {
      if (existsSync(executable)) runControl(executable, '--quit');
    };
  });

  ctx.inject(['commands'], (commandCtx) => {
    const commands = typeof commandCtx.get === 'function' ? commandCtx.get('commands') : commandCtx.commands;
    if (!commands || typeof commands.register !== 'function') return;
    commandCtx.effect(() => commands.register({
      name: 'sysmon',
      description: '系统监视器悬浮窗：显示、隐藏、状态与 CPU 温度授权',
      input: { hint: 'show | hide | toggle | status | auth | quit' },
      handler: async (invocation) => handleCommand(invocation?.rawInput ?? '', executable),
    }));
  });
}
