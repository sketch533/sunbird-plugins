// @description Shows mini avatars of users who reacted directly inside reaction pills (Vencord WhoReacted port) + fixed "Who reacted" sheet
// @version 3.0.0
// @author Shamil
// @platform windows-x86_64
// @permissions gateway discord native

const NATIVE_SHA256 = "__SHA256__";
const NATIVE_URL = "__NATIVE_URL__";

let libId = null;
let alive = true;
let pumping = false;
let lastKnownChannelId = null;
let rateLimitUntil = 0;
let redrawWaveActive = false;
let redrawNeedExtra = false;
let redrawTrigger = null;

const recentDiags = [];
const deferred = [];
const deferredKeys = new Set();
const msgToChannel = new Map();
const msgEmojiKeyToApi = new Map();

function pushDiag(entry) {
  if (!entry) return;
  if (recentDiags.length >= 3) recentDiags.shift();
  recentDiags.push(entry);
}

function triggerRedrawNow() {
  if (alive && redrawTrigger && typeof redrawTrigger.update === "function") {
    try { redrawTrigger.update(); } catch (_) {}
  }
}

async function scheduleMessagesRedraw() {
  if (!alive) return;
  if (redrawWaveActive) {
    redrawNeedExtra = true;
    return;
  }
  redrawWaveActive = true;
  try {
    await phoenix.sleep(30);
    triggerRedrawNow();
    await phoenix.sleep(320);
    triggerRedrawNow();
    await phoenix.sleep(550);
    triggerRedrawNow();
    if (redrawNeedExtra) {
      redrawNeedExtra = false;
      await phoenix.sleep(300);
      triggerRedrawNow();
    }
  } finally {
    redrawWaveActive = false;
    redrawNeedExtra = false;
  }
}

function rememberMessage(m) {
  if (!m || !m.id || !m.channel_id) return;
  lastKnownChannelId = String(m.channel_id);
  if (msgToChannel.size > 4096) {
    const firstKey = msgToChannel.keys().next().value;
    if (firstKey) msgToChannel.delete(firstKey);
  }
  msgToChannel.set(String(m.id), String(m.channel_id));
  if (Array.isArray(m.reactions)) {
    for (const r of m.reactions) {
      const e = r?.emoji;
      if (e?.id && e?.name) {
        if (msgEmojiKeyToApi.size > 4096) {
          const fk = msgEmojiKeyToApi.keys().next().value;
          if (fk) msgEmojiKeyToApi.delete(fk);
        }
        msgEmojiKeyToApi.set(`${m.id}:${e.id}`, `${e.name}:${e.id}`);
      } else if (!e?.id && e?.name) {
        const norm = String(e.name).replace(/\uFE0F/g, "");
        if (msgEmojiKeyToApi.size > 4096) {
          const fk = msgEmojiKeyToApi.keys().next().value;
          if (fk) msgEmojiKeyToApi.delete(fk);
        }
        msgEmojiKeyToApi.set(`${m.id}:${norm}`, String(e.name));
      }
    }
  }
}

function clampNum(v, lo, hi, fb) {
  const n = Math.round(Number(v));
  return Number.isFinite(n) ? Math.max(lo, Math.min(hi, n)) : fb;
}

const settings = phoenix.settings.define({
  enabled: {
    type: "switch",
    title: "Show reactor avatars inline",
    description: "Render circular user avatars directly inside message reaction pills (like Vencord WhoReacted)",
    default: true,
    onChange: () => pushConfig(),
  },
  maxAvatars: {
    type: "number",
    title: "Max avatars per reaction (1-6)",
    default: 5,
    onChange: () => pushConfig(),
  },
  avatarSize: {
    type: "number",
    title: "Avatar size (px, 12-22)",
    default: 16,
    onChange: () => pushConfig(),
  },
  showStatus: {
    type: "button",
    title: "Check native hook status",
    onPress: () => {
      if (libId === null || !phoenix.native) {
        phoenix.ui.toast("WhoReacted: native DLL not loaded");
        return;
      }
      const st = phoenix.native.call(libId, "wr_status", "") || "(empty)";
      const diag = recentDiags.join(" ; ") || "none";
      const full = `${st} | ${diag}`;
      phoenix.log.info("[who-reacted]", full);
      phoenix.ui.toast(full);
    },
  },
});

function pushConfig() {
  if (libId === null || !phoenix.native) return;
  const en = settings.enabled ? 1 : 0;
  const maxAv = clampNum(settings.maxAvatars, 1, 6, 5);
  const sz = clampNum(settings.avatarSize, 12, 22, 16);
  try { phoenix.native.call(libId, "wr_set_config", `${en},${maxAv},${sz}`); } catch (_) {}
  scheduleMessagesRedraw();
}

function avatarUrl(u) {
  if (!u || !u.id) return "";
  if (u.avatar) {
    return `https://cdn.discordapp.com/avatars/${u.id}/${u.avatar}.webp?size=32`;
  }
  let idx = 0;
  try {
    if (u.discriminator && u.discriminator !== "0") {
      idx = Number(u.discriminator) % 5;
    } else {
      idx = Number((BigInt(u.id) >> 22n) % 6n);
    }
  } catch (_) {}
  return `https://cdn.discordapp.com/embed/avatars/${idx}.png`;
}

function resolveApiEmoji(msgId, emojiKey) {
  const isBurst = emojiKey.endsWith("-b");
  const type = isBurst ? 1 : 0;
  const base = emojiKey.replace(/-[nb]$/, "");
  const isCustom = /^\d{15,20}$/.test(base);
  const mapped =
    msgEmojiKeyToApi.get(`${msgId}:${base}`) ||
    (!isCustom ? msgEmojiKeyToApi.get(`${msgId}:${base.replace(/\uFE0F/g, "")}`) : null);
  if (mapped) return { apiEmoji: mapped, type, isCustom };
  if (isCustom) return { apiEmoji: `e:${base}`, type, isCustom };
  return { apiEmoji: base, type, isCustom };
}

function resolveChannelId(msgId, chIdFromDll) {
  if (chIdFromDll && chIdFromDll !== "0" && /^\d{15,20}$/.test(chIdFromDll)) {
    lastKnownChannelId = chIdFromDll;
  }
  return msgToChannel.get(msgId) ||
         (chIdFromDll && chIdFromDll !== "0" ? chIdFromDll : null) ||
         lastKnownChannelId;
}

async function fetchOneReaction(chId, msgId, emojiKey) {
  const t0 = Date.now();
  const { apiEmoji, type, isCustom } = resolveApiEmoji(msgId, emojiKey);
  const maxAv = clampNum(settings.maxAvatars, 1, 6, 5);
  const buildPath = (e) =>
    `/channels/${chId}/messages/${msgId}/reactions/${encodeURIComponent(e)}?limit=${maxAv}&type=${type}`;

  try {
    let res = await phoenix.discord.get(buildPath(apiEmoji));
    if (!isCustom && res.status === 400 && apiEmoji.includes("\uFE0F")) {
      res = await phoenix.discord.get(buildPath(apiEmoji.replace(/\uFE0F/g, "")));
    }

    try {
      const rem = res.headers?.get?.("x-ratelimit-remaining");
      const resetAfter = Number(res.headers?.get?.("x-ratelimit-reset-after"));
      if (rem === "0" && Number.isFinite(resetAfter) && resetAfter > 0) {
        rateLimitUntil = Math.max(
          rateLimitUntil,
          Date.now() + Math.min(5000, Math.round(resetAfter * 1000) + 50)
        );
      }
    } catch (_) {}

    if (res.status === 429) {
      let waitMs = 1500;
      try {
        const body = await res.json();
        if (body && Number.isFinite(Number(body.retry_after))) {
          waitMs = Math.min(5000, Math.max(300, Math.round(Number(body.retry_after) * 1000)));
        }
      } catch (_) {}
      rateLimitUntil = Math.max(rateLimitUntil, Date.now() + waitMs);
      pushDiag(`${emojiKey}:429:${Date.now() - t0}ms`);
      return { ok: false, retry: true, waitMs };
    }

    if (!res.ok) {
      pushDiag(`${emojiKey}:${res.status}:${Date.now() - t0}ms`);
      return { ok: false, retry: false };
    }

    const users = await res.json();
    if (!Array.isArray(users)) {
      pushDiag(`${emojiKey}:nonarr:${Date.now() - t0}ms`);
      return { ok: false, retry: false };
    }

    const urls = users.slice(0, maxAv).map(avatarUrl).filter(Boolean);
    pushDiag(`${emojiKey}:${res.status}:n${urls.length}:${Date.now() - t0}ms`);
    return { ok: true, urls: urls.join("|") };
  } catch (err) {
    pushDiag(`${emojiKey}:err:${Date.now() - t0}ms`);
    return { ok: false, retry: false };
  }
}

function cmpSnowflakeAsc(a, b) {
  if (a.length !== b.length) return a.length - b.length;
  return a < b ? -1 : a > b ? 1 : 0;
}

async function pumpPending() {
  if (pumping || libId === null || !phoenix.native || !settings.enabled) return false;
  pumping = true;
  let processed = 0;
  try {
    const raw = phoenix.native.call(libId, "wr_poll_pending", "") || "";
    const lines = raw.split("\n").map((s) => s.trim()).filter(Boolean);
    for (const line of lines) {
      const parts = line.split("\t");
      let chIdFromDll = null;
      let msgId = "";
      let emojiKey = "";
      if (parts.length === 2) {
        [msgId, emojiKey] = parts;
      } else if (parts.length >= 3) {
        [chIdFromDll, msgId, emojiKey] = parts;
      } else {
        continue;
      }
      const key = `${msgId}:${emojiKey}`;
      if (!deferredKeys.has(key) && deferred.length < 128) {
        deferredKeys.add(key);
        deferred.push({ chIdFromDll, msgId, emojiKey, key, tries: 0 });
      }
    }
    if (deferred.length === 0) return false;

    const now = Date.now();
    if (now < rateLimitUntil) {
      await phoenix.sleep(Math.min(rateLimitUntil - now, 1000));
      return deferred.length > 0;
    }

    deferred.sort((a, b) => cmpSnowflakeAsc(a.msgId, b.msgId));

    const stillWaiting = [];
    const maxPerPump = 10;
    const concurrency = 2;

    async function worker() {
      while (alive && deferred.length > 0 && processed < maxPerPump && Date.now() >= rateLimitUntil) {
        const item = deferred.pop();
        if (!item) break;
        const chId = resolveChannelId(item.msgId, item.chIdFromDll);
        if (!chId) {
          pushDiag(`${item.emojiKey}:no-ch`);
          stillWaiting.push(item);
          continue;
        }
        processed++;
        const result = await fetchOneReaction(chId, item.msgId, item.emojiKey);
        if (!result.ok && result.retry && (item.tries || 0) < 3) {
          rateLimitUntil = Math.max(rateLimitUntil, Date.now() + (result.waitMs || 1500));
          item.tries = (item.tries || 0) + 1;
          stillWaiting.push(item);
          continue;
        }
        deferredKeys.delete(item.key);
        if (alive && libId !== null && phoenix.native) {
          const urls = result.ok ? result.urls : "";
          try {
            phoenix.native.call(libId, "wr_set_reactors", `${item.msgId}\t${item.emojiKey}\t${urls}`);
          } catch (_) {}
          if (result.ok) scheduleMessagesRedraw();
        }
      }
    }

    const workers = [];
    const n = Math.min(concurrency, deferred.length);
    for (let i = 0; i < n; i++) workers.push(worker());
    await Promise.all(workers);

    for (const w of stillWaiting) {
      if (deferred.length < 128) deferred.push(w);
      else deferredKeys.delete(w.key);
    }

    return processed > 0 || deferred.length > 0;
  } finally {
    pumping = false;
  }
}

const unsubs = [];

try {
  redrawTrigger = phoenix.ui.addMessageAccessory({ render: () => null });
  unsubs.push(redrawTrigger);
} catch (_) {}

try {
  unsubs.push(
    phoenix.discord.onResponse(
      { method: "GET", pathPrefix: "/channels/", pathIncludes: "/reactions/" },
      (res) => {
        try {
          if (res.status < 200 || res.status >= 300 || !res.path || libId === null || !phoenix.native) return;
          const m = res.path.match(/\/channels\/(\d+)\/messages\/(\d+)\/reactions\/([^/?]+)(?:\?([^#]*))?/);
          if (!m) return;
          const [, chId, msgId, rawEmoji, query = ""] = m;
          lastKnownChannelId = chId;
          msgToChannel.set(msgId, chId);
          const users = res.json ? res.json() : JSON.parse(res.body);
          if (!Array.isArray(users)) return;
          const decoded = decodeURIComponent(rawEmoji);
          const colonIdx = decoded.lastIndexOf(":");
          const baseKey = colonIdx >= 0 && /^\d{15,20}$/.test(decoded.slice(colonIdx + 1))
            ? decoded.slice(colonIdx + 1)
            : decoded;
          const isBurst = /(?:^|&)type=1(?:&|$)/.test(query);
          const suffix = isBurst ? "-b" : "-n";
          const maxAv = clampNum(settings.maxAvatars, 1, 6, 5);
          const urls = users.slice(0, maxAv).map(avatarUrl).filter(Boolean).join("|");
          phoenix.native.call(libId, "wr_set_reactors", `${msgId}\t${baseKey}${suffix}\t${urls}`);
          scheduleMessagesRedraw();
        } catch (_) {}
      }
    )
  );
} catch (_) {}

try {
  unsubs.push(
    phoenix.discord.onResponse(
      { method: "GET", pathPrefix: "/channels/", pathIncludes: "/messages" },
      (res) => {
        try {
          if (res.status < 200 || res.status >= 300 || !res.body) return;
          const data = JSON.parse(res.body);
          if (Array.isArray(data)) {
            for (const m of data) rememberMessage(m);
          } else if (data && data.id) {
            rememberMessage(data);
          }
        } catch (_) {}
      }
    )
  );
} catch (_) {}

function onGw(names, fn) {
  for (const n of names) {
    const sig = phoenix.gateway[n];
    if (sig) {
      unsubs.push(phoenix.on(sig, fn));
      break;
    }
  }
}

onGw(["messageCreate", "MESSAGE_CREATE"], (m) => {
  rememberMessage(m);
});

onGw(["MESSAGE_REACTION_ADD", "messageReactionAdd"], (d) => {
  if (!d?.message_id) return;
  if (d.channel_id) {
    lastKnownChannelId = String(d.channel_id);
    msgToChannel.set(String(d.message_id), String(d.channel_id));
  }
  if (d.emoji?.id && d.emoji?.name) {
    msgEmojiKeyToApi.set(`${d.message_id}:${d.emoji.id}`, `${d.emoji.name}:${d.emoji.id}`);
  }
  const ek = d.emoji?.id ? String(d.emoji.id) : (d.emoji?.name || "");
  if (libId !== null && phoenix.native && ek) {
    try {
      phoenix.native.call(libId, "wr_invalidate", `${d.message_id}\t${ek}-n`);
      phoenix.native.call(libId, "wr_invalidate", `${d.message_id}\t${ek}-b`);
    } catch (_) {}
  }
});

onGw(["MESSAGE_REACTION_REMOVE", "messageReactionRemove"], (d) => {
  if (!d?.message_id) return;
  if (d.channel_id) {
    lastKnownChannelId = String(d.channel_id);
    msgToChannel.set(String(d.message_id), String(d.channel_id));
  }
  const ek = d.emoji?.id ? String(d.emoji.id) : (d.emoji?.name || "");
  if (libId !== null && phoenix.native && ek) {
    try {
      phoenix.native.call(libId, "wr_invalidate", `${d.message_id}\t${ek}-n`);
      phoenix.native.call(libId, "wr_invalidate", `${d.message_id}\t${ek}-b`);
    } catch (_) {}
  }
});

onGw(["MESSAGE_REACTION_REMOVE_ALL", "messageReactionRemoveAll"], (d) => {
  if (d?.message_id && libId !== null && phoenix.native) {
    try { phoenix.native.call(libId, "wr_invalidate", String(d.message_id)); } catch (_) {}
  }
});

onGw(["MESSAGE_REACTION_REMOVE_EMOJI", "messageReactionRemoveEmoji"], (d) => {
  if (!d?.message_id) return;
  const ek = d.emoji?.id ? String(d.emoji.id) : (d.emoji?.name || "");
  if (libId !== null && phoenix.native && ek) {
    try {
      phoenix.native.call(libId, "wr_invalidate", `${d.message_id}\t${ek}-n`);
      phoenix.native.call(libId, "wr_invalidate", `${d.message_id}\t${ek}-b`);
    } catch (_) {}
  }
});

const dispName = (u) => u.global_name || u.username || u.id;

unsubs.push(
  phoenix.ui.addMessageAction({
    label: "Who reacted",
    visible: (ctx) => (ctx.message?.reactions?.length ?? 0) > 0,
    async onPress(ctx) {
      const m = ctx.message;
      const channel = m?.channel_id ?? ctx.channelId;
      if (!m || !channel) {
        phoenix.ui.toast("Who reacted: message/channel not found");
        return;
      }
      const lines = [];
      for (const r of (m.reactions || []).slice(0, 12)) {
        const e = r.emoji ?? {};
        const key = encodeURIComponent(e.id ? `${e.name}:${e.id}` : e.name);
        const label = e.id ? `:${e.name}:` : e.name;
        try {
          const res = await phoenix.discord.get(`/channels/${channel}/messages/${m.id}/reactions/${key}?limit=100`);
          if (!res.ok) { lines.push(`${label} (HTTP ${res.status})`); continue; }
          const users = await res.json();
          const count = r.count ?? users.length;
          lines.push(`${label} (${count}): ${users.map(dispName).join(", ")}${users.length < count ? ` +${count - users.length}` : ""}`);
        } catch (err) {
          lines.push(`${label} (error: ${err?.message ?? err})`);
        }
      }
      const text = lines.join("\n") || "No reactions.";
      try {
        await phoenix.ui.showSheet({ title: "Who reacted", text });
      } catch (_) {
        phoenix.ui.toast(text.slice(0, 180));
      }
    },
  })
);

phoenix.onUnload(() => {
  alive = false;
  libId = null;
  for (const u of unsubs) {
    try { if (typeof u === "function") u(); } catch (_) {}
  }
});

(async () => {
  if (!phoenix.native) {
    phoenix.log.info("[who-reacted] waiting for native permission acceptance...");
    return;
  }
  try {
    libId = await phoenix.native.load(NATIVE_URL, NATIVE_SHA256);
    pushConfig();

    while (alive) {
      const hadWork = await pumpPending();
      await phoenix.sleep(hadWork ? 40 : 120);
    }
  } catch (e) {
    phoenix.log.error("[who-reacted] init failed:", e);
  }
})();
