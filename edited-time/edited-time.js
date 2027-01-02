// @description Shows exact edit timestamp (down to seconds) on edited messages, with optional threshold to skip quick typo edits
// @version 1.0.0
// @author Shamil
// @permissions gateway

const MAX_CACHE = 4000;
const msgTimes = new Map(); // messageId -> { tsMs, editedMs }
const unsubs = [];
let accessory = null;

function clampNum(v, lo, hi, fallback) {
  const n = Number(v);
  if (!Number.isFinite(n)) return fallback;
  return Math.max(lo, Math.min(hi, Math.round(n)));
}

const settings = phoenix.settings.define({
  enabled: {
    type: "switch",
    title: "Show exact edited timestamp",
    description: "Display the exact time (with seconds) when a message was last edited in the message header",
    default: true,
    onChange: () => accessory?.update?.(),
  },
  minDelaySeconds: {
    type: "number",
    title: "Minimum edit delay in seconds (0-86400)",
    description: "Skip showing edited time for quick typo fixes made within this many seconds of sending",
    default: 0,
    onChange: () => accessory?.update?.(),
  },
  showGap: {
    type: "switch",
    title: "Show elapsed time since sent",
    description: "Append how long after the original message the edit occurred (e.g. +2m 15s)",
    default: false,
    onChange: () => accessory?.update?.(),
  },
  use24h: {
    type: "switch",
    title: "Use 24-hour clock",
    description: "Format hours as 00-23 instead of 12-hour AM/PM",
    default: true,
    onChange: () => accessory?.update?.(),
  },
  alwaysShowDate: {
    type: "switch",
    title: "Always show date",
    description: "Include DD.MM even when the message was edited on the same calendar day",
    default: false,
    onChange: () => accessory?.update?.(),
  },
});

function pad2(n) {
  return n < 10 ? "0" + n : String(n);
}

function parseIsoMs(val) {
  if (typeof val !== "string" || val.length === 0) return NaN;
  const ms = Date.parse(val);
  return Number.isFinite(ms) ? ms : NaN;
}

function rememberMessage(msg) {
  if (!msg || !msg.id) return false;
  const id = String(msg.id);
  const tsMs = parseIsoMs(msg.timestamp);
  const editedMs = parseIsoMs(msg.edited_timestamp);
  const prev = msgTimes.get(id);

  const nextTs = Number.isFinite(tsMs) ? tsMs : (prev ? prev.tsMs : NaN);
  const nextEdited = Number.isFinite(editedMs) ? editedMs : (prev ? prev.editedMs : NaN);
  if (!Number.isFinite(nextTs) && !Number.isFinite(nextEdited)) return false;

  if (prev) {
    msgTimes.delete(id);
  } else if (msgTimes.size >= MAX_CACHE) {
    const oldestKey = msgTimes.keys().next().value;
    if (oldestKey !== undefined) msgTimes.delete(oldestKey);
  }
  msgTimes.set(id, { tsMs: nextTs, editedMs: nextEdited });
  return Number.isFinite(editedMs);
}

function formatClock(d, use24h) {
  const h = d.getHours();
  const m = pad2(d.getMinutes());
  const s = pad2(d.getSeconds());
  if (use24h) {
    return `${pad2(h)}:${m}:${s}`;
  }
  const suffix = h >= 12 ? "PM" : "AM";
  const h12 = h % 12 === 0 ? 12 : h % 12;
  return `${h12}:${m}:${s} ${suffix}`;
}

function sameCalendarDay(a, b) {
  return a.getFullYear() === b.getFullYear() &&
         a.getMonth() === b.getMonth() &&
         a.getDate() === b.getDate();
}

function formatGap(diffMs) {
  const totalSec = Math.max(0, Math.floor(diffMs / 1000));
  if (totalSec < 60) return `+${totalSec}s`;
  const days = Math.floor(totalSec / 86400);
  const hours = Math.floor((totalSec % 86400) / 3600);
  const mins = Math.floor((totalSec % 3600) / 60);
  const secs = totalSec % 60;
  if (days > 0) return hours > 0 ? `+${days}d ${hours}h` : `+${days}d`;
  if (hours > 0) return mins > 0 ? `+${hours}h ${mins}m` : `+${hours}h`;
  return secs > 0 ? `+${mins}m ${secs}s` : `+${mins}m`;
}

function formatEditedText(editedMs, tsMs) {
  const ed = new Date(editedMs);
  const use24h = Boolean(settings.use24h);
  const alwaysDate = Boolean(settings.alwaysShowDate);

  let showDate = alwaysDate;
  let showYear = false;
  if (Number.isFinite(tsMs)) {
    const td = new Date(tsMs);
    if (!sameCalendarDay(ed, td)) showDate = true;
    if (ed.getFullYear() !== td.getFullYear()) showYear = true;
  } else {
    const now = new Date();
    if (!sameCalendarDay(ed, now)) showDate = true;
    if (ed.getFullYear() !== now.getFullYear()) showYear = true;
  }

  let out = "";
  if (showDate) {
    out = `${pad2(ed.getDate())}.${pad2(ed.getMonth() + 1)}`;
    if (showYear) out += `.${ed.getFullYear()}`;
    out += " ";
  }
  out += formatClock(ed, use24h);

  if (settings.showGap && Number.isFinite(tsMs) && editedMs > tsMs) {
    out += ` (${formatGap(editedMs - tsMs)})`;
  }
  return out;
}

function onGw(names, fn) {
  for (const n of names) {
    const sig = phoenix.gateway[n];
    if (sig) {
      unsubs.push(phoenix.on(sig, fn));
      break;
    }
  }
}

accessory = phoenix.ui.addMessageAccessory({
  placement: "header",
  priority: 20,
  render(ctx) {
    if (!settings.enabled) return null;
    const msg = ctx?.message;
    if (msg) rememberMessage(msg);

    const id = ctx?.messageId ? String(ctx.messageId) : (msg?.id ? String(msg.id) : "");
    const cached = id ? msgTimes.get(id) : undefined;
    const tsMsRaw = msg ? parseIsoMs(msg.timestamp) : NaN;
    const edMsRaw = msg ? parseIsoMs(msg.edited_timestamp) : NaN;
    const tsMs = Number.isFinite(tsMsRaw) ? tsMsRaw : (cached ? cached.tsMs : NaN);
    const editedMs = Number.isFinite(edMsRaw) ? edMsRaw : (cached ? cached.editedMs : NaN);

    if (!Number.isFinite(editedMs)) return null;

    const minDelay = clampNum(settings.minDelaySeconds, 0, 86400, 0);
    if (Number.isFinite(tsMs) && minDelay > 0 && (editedMs - tsMs) < minDelay * 1000) {
      return null;
    }

    return {
      text: `(edited ${formatEditedText(editedMs, tsMs)})`,
      color: 0xFF949BA4,
    };
  },
});
unsubs.push(accessory);

onGw(["messageCreate", "MESSAGE_CREATE"], (d) => {
  rememberMessage(d);
});

onGw(["messageUpdate", "MESSAGE_UPDATE"], (d) => {
  if (!d || !d.id) return;
  const hasEdit = rememberMessage(d);
  if (hasEdit) {
    accessory?.update?.(String(d.id));
  }
});

phoenix.onUnload(() => {
  for (const u of unsubs) {
    try { if (typeof u === "function") u(); } catch (_) {}
  }
  unsubs.length = 0;
  msgTimes.clear();
  accessory = null;
});
