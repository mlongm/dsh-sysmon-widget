import { spawn, spawnSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, renameSync, statSync, unlinkSync, writeFileSync } from 'node:fs';
import { homedir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

export const name = 'sysmon-widget';
const packageDir = dirname(fileURLToPath(import.meta.url));
const bundledDir = join(packageDir, 'bin');
const bundledFiles = ['SystemMonitorWidget.exe', 'SensorBridge.exe', 'LibreHardwareMonitorLib.dll'];
const pluginVersion = '2.1.0';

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

function cleanLine(value) {
  return String(value ?? '').replace(/[\t\r\n]+/g, ' ').replace(/\s{2,}/g, ' ').trim();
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

function sessionLastEventTime(session) {
  try {
    if (Number(session?.seq) > 0) {
      const event = session.eventAt(session.seq - 1);
      if (typeof event?.time === 'number') return event.time;
    }
  } catch {
    // A store whose log is still loading simply has no recent-activity timestamp yet.
  }
  return 0;
}

function jobOutputTail(jobs, job, caller) {
  try {
    const total = Number(job.output?.total ?? 0);
    const earliest = Number(job.output?.earliest ?? 0);
    if (!(total > earliest)) return '';
    const read = jobs.readAt(job.id, Math.max(earliest, total - 4096), caller);
    const chunks = Array.isArray(read?.chunks) ? read.chunks : [];
    const text = chunks.map((chunk) => String(chunk?.text ?? '')).join('');
    const plain = text
      .replace(/\x1b\[[0-?]*[ -/]*[@-~]/g, '')
      .replace(/\r/g, '\n');
    const lines = plain.split('\n').map(cleanLine).filter(Boolean);
    const last = lines[lines.length - 1] ?? '';
    return last.length > 140 ? `…${last.slice(-140)}` : last;
  } catch {
    return '';
  }
}

function startDshStatsPublisher(ctx) {
  const target = metricsFile();
  const temporary = `${target}.tmp`;
  let disposed = false;
  let lastBalanceAttempt = 0;
  let balanceBusy = false;
  let balance = { state: 'loading', wallets: [], bonusWallets: [], updatedAt: 0 };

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

  function collectSnapshot() {
    const sessions = typeof ctx.get === 'function' ? ctx.get('sessions') : undefined;
    const projections = typeof ctx.get === 'function' ? ctx.get('sessionProjections') : undefined;
    const jobs = typeof ctx.get === 'function' ? ctx.get('jobs') : undefined;
    const liveSessions = sessions && typeof sessions.list === 'function'
      ? (() => { try { return sessions.list(); } catch { return []; } })()
      : [];

    let throughput = -1;
    if (projections && typeof projections.getProjections === 'function' && liveSessions.length > 0) {
      let current = null;
      let newest = -1;
      for (const session of liveSessions) {
        const at = sessionLastEventTime(session);
        if (current === null || at > newest) {
          current = session;
          newest = at;
        }
      }
      if (current !== null) {
        try {
          const snapshot = projections.getProjections(current, ['sessionStats']);
          const stats = snapshot?.values?.sessionStats;
          if (stats && Number.isFinite(stats.decodeMs) && Number.isFinite(stats.decodeTokens)) {
            throughput = stats.decodeMs > 0 ? stats.decodeTokens / (stats.decodeMs / 1000) : 0;
          }
        } catch {
          throughput = -1;
        }
      }
    }

    let tasksState = 'unavailable';
    const active = new Map();
    if (jobs && typeof jobs.list === 'function') {
      tasksState = 'ready';
      const accept = (job, caller) => {
        if (job && (job.status === 'running' || job.status === 'stopping')) active.set(job.id, { job, caller });
      };
      try {
        for (const job of jobs.list()) accept(job, undefined);
      } catch {
        // An unavailable sub-registry still leaves owned jobs readable below.
      }
      for (const session of liveSessions) {
        try {
          for (const job of jobs.list(session.id)) accept(job, session.id);
        } catch {
          // One disposed session must not hide the other sessions' active jobs.
        }
      }
    }
    const items = [...active.values()]
      .sort((a, b) => Number(a.job.startedAt ?? 0) - Number(b.job.startedAt ?? 0))
      .map(({ job, caller }) => {
        const progress = cleanLine(job.progress) || cleanLine(job.detail) || jobOutputTail(jobs, job, caller)
          || (job.status === 'stopping' ? '正在停止…' : '运行中 · 等待进度上报');
        return {
          label: cleanLine(job.label) || cleanLine(job.kind) || 'DSH 任务',
          status: job.status === 'stopping' ? 'stopping' : 'running',
          progress,
        };
      });

    return {
      throughput,
      tasksState,
      tasksTotal: items.length,
      items: items.slice(0, 32),
      balance,
    };
  }

  function publish() {
    if (disposed) return;
    try {
      const snapshot = collectSnapshot();
      const normal = formatWallets(snapshot.balance.wallets);
      const bonus = formatWallets(snapshot.balance.bonusWallets, true);
      const lines = [
        'DSHM1',
        `ts=${Date.now()}`,
        `throughput=${Number.isFinite(snapshot.throughput) && snapshot.throughput >= 0
          ? snapshot.throughput.toFixed(3)
          : '-1'}`,
        `balanceState=${snapshot.balance.state}`,
        `balanceMain=${normal}`,
        `balanceBonus=${bonus}`,
        `balanceUpdated=${snapshot.balance.updatedAt}`,
        `tasksState=${snapshot.tasksState}`,
        `taskCount=${snapshot.tasksTotal}`,
      ];
      for (const item of snapshot.items) {
        lines.push(`task=${item.label}\t${item.progress}\t${item.status}`);
      }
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
  }, 1000);
  if (typeof timer.unref === 'function') timer.unref();
  void refreshBalance();
  publish();
  return () => {
    disposed = true;
    clearInterval(timer);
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
