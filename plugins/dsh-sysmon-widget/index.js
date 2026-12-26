import { spawn, spawnSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, renameSync, statSync, unlinkSync, writeFileSync } from 'node:fs';
import { homedir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

export const name = 'sysmon-widget';
const packageDir = dirname(fileURLToPath(import.meta.url));
const bundledDir = join(packageDir, 'bin');
const bundledFiles = ['SystemMonitorWidget.exe', 'SensorBridge.exe', 'LibreHardwareMonitorLib.dll'];
const pluginVersion = '2.2.0';

function installDirectory() {
  const localAppData = process.env.LOCALAPPDATA || join(homedir(), 'AppData', 'Local');
  return join(localAppData, 'Programs', 'SystemMonitorWidget');
}

function defaultExecutable() {
  return join(installDirectory(), 'SystemMonitorWidget.exe');
}

function metricsFile() {
  return join(installDirectory(), 'dsh-metrics.txt');
}

function formatMoney(amount, currency) {
  const value = Number(amount);
  if (!Number.isFinite(value)) return '';
  const symbol = currency === 'CNY' ? '¥' : currency === 'USD' ? '$' : `${currency} `;
  if (value < 0) return `-${symbol}${Math.abs(value).toFixed(2)}`;
  return `${symbol}${value.toFixed(2)}`;
}

function formatWallets(wallets, positiveOnly = false) {
  if (!Array.isArray(wallets)) return '';
  return wallets
    .filter((wallet) => wallet && typeof wallet.balance === 'string'
      && (!positiveOnly || Number(wallet.balance) > 0))
    .map((wallet) => formatMoney(wallet.balance, wallet.currency))
    .filter(Boolean)
    .join('  ');
}

function startDshStatsPublisher(ctx) {
  const target = metricsFile();
  const temporary = `${target}.tmp`;
  const tokenWindowMs = 2000;
  let disposed = false;
  let lastBalanceAttempt = 0;
  let balanceBusy = false;
  let balance = { state: 'loading', wallets: [], bonusWallets: [], updatedAt: 0 };
  const streams = new Map();

  function onAssistantStream(payload) {
    const agent = payload && payload.agent;
    const frame = payload && payload.frame;
    const id = agent && (agent.id ?? (agent.session && agent.session.id));
    if (id === undefined || id === null || !frame) return;
    if (frame.type === 'start') {
      streams.set(id, { attemptId: frame.attemptId, tokens: 0, points: [], active: true, lastAt: Number.isFinite(frame.time) ? frame.time : Date.now() });
      return;
    }
    let state = streams.get(id);
    if (frame.type === 'end') {
      if (state && state.attemptId === frame.attemptId) state.active = false;
      return;
    }
    if (frame.type !== 'chunk') return;
    if (!state || state.attemptId !== frame.attemptId) {
      state = { attemptId: frame.attemptId, tokens: 0, points: [], active: true, lastAt: 0 };
      streams.set(id, state);
    }
    const chunk = frame.chunk;
    if (!chunk) return;
    let chars = 0;
    if (chunk.type === 'text-delta' || chunk.type === 'reasoning-delta') {
      chars = typeof chunk.text === 'string' ? chunk.text.length : 0;
    } else if (chunk.type === 'tool-call-delta') {
      chars = (typeof chunk.argumentsDelta === 'string' ? chunk.argumentsDelta.length : 0)
        + (typeof chunk.name === 'string' ? chunk.name.length : 0);
    }
    if (chars <= 0) return;
    const now = Number.isFinite(frame.time) ? frame.time : Date.now();
    state.tokens += chars / 4;
    state.points.push({ t: now, tokens: state.tokens });
    state.lastAt = now;
    state.active = true;
    while (state.points.length > 2 && now - state.points[0].t > tokenWindowMs * 2) state.points.shift();
  }

  const offStream = typeof ctx.on === 'function' ? ctx.on('agent/assistant-stream', onAssistantStream) : null;

  function instantTokensPerSecond(now) {
    let chosen = null;
    for (const state of streams.values()) {
      if (!state.active || state.points.length < 2) continue;
      if (chosen === null || state.lastAt > chosen.lastAt) chosen = state;
    }
    if (chosen === null) return 0;
    const cutoff = now - tokenWindowMs;
    while (chosen.points.length > 1 && chosen.points[1].t <= cutoff) chosen.points.shift();
    if (chosen.points.length < 2) return 0;
    const first = chosen.points[0];
    const last = chosen.points[chosen.points.length - 1];
    const elapsedMs = Math.max(now - first.t, last.t - first.t, 1);
    const tokens = last.tokens - first.tokens;
    if (!Number.isFinite(tokens) || tokens <= 0) return 0;
    return tokens * 1000 / elapsedMs;
  }

  async function refreshBalance() {
    if (disposed || balanceBusy) return;
    if (Date.now() - lastBalanceAttempt < 60_000) return;
    lastBalanceAttempt = Date.now();
    const account = typeof ctx.get === 'function' ? ctx.get('deepseekAccount') : undefined;
    if (!account || typeof account.getBalance !== 'function') {
      balance = { ...balance, state: 'unavailable', updatedAt: Date.now() };
      return;
    }
    balanceBusy = true;
    try {
      const result = await account.getBalance({
        version: pluginVersion,
        locale: 'zh-CN',
        timezoneOffsetSeconds: -new Date().getTimezoneOffset() * 60,
      });
      if (disposed) return;
      if (result === null) {
        balance = { state: 'signed-out', wallets: [], bonusWallets: [], updatedAt: Date.now() };
      } else if (result?.status === 'ready') {
        balance = {
          state: 'ready',
          wallets: Array.isArray(result.value) ? result.value : [],
          bonusWallets: Array.isArray(result.bonusWallets) ? result.bonusWallets : [],
          updatedAt: Date.now(),
        };
      } else {
        balance = { ...balance, state: 'failed', updatedAt: Date.now() };
      }
    } catch {
      if (!disposed) balance = { ...balance, state: 'failed', updatedAt: Date.now() };
    } finally {
      balanceBusy = false;
    }
  }

  function publish() {
    if (disposed) return;
    try {
      const now = Date.now();
      const throughput = instantTokensPerSecond(now);
      const normal = formatWallets(balance.wallets);
      const bonus = formatWallets(balance.bonusWallets, true);
      const lines = [
        'DSHM2',
        `ts=${now}`,
        `throughput=${Number.isFinite(throughput) && throughput >= 0 ? throughput.toFixed(3) : '-1'}`,
        `balanceState=${balance.state}`,
        `balanceMain=${normal}`,
        `balanceBonus=${bonus}`,
        `balanceUpdated=${balance.updatedAt}`,
      ];
      mkdirSync(installDirectory(), { recursive: true });
      writeFileSync(temporary, `${lines.join('\n')}\n`, 'utf8');
      try {
        renameSync(temporary, target);
      } catch {
        writeFileSync(target, `${lines.join('\n')}\n`, 'utf8');
        try { unlinkSync(temporary); } catch { /* best effort */ }
      }
    } catch {
      // The native widget keeps showing the remaining system metrics if a snapshot cannot be published.
    }
  }

  const timer = setInterval(() => {
    void refreshBalance();
    publish();
  }, 500);
  if (typeof timer.unref === 'function') timer.unref();
  void refreshBalance();
  publish();
  return () => {
    disposed = true;
    clearInterval(timer);
    if (typeof offStream === 'function') offStream();
    else if (offStream && typeof offStream.dispose === 'function') offStream.dispose();
    try { unlinkSync(temporary); } catch { /* best effort */ }
    try { unlinkSync(target); } catch { /* best effort */ }
  };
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
  ctx.effect(() => startDshStatsPublisher(ctx));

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
