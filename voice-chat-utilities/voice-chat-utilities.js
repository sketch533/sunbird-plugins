// @description Vencord/Equicord VoiceChatUtilities: right-click submenu on voice channels (mention, disconnect, mute, deafen, move all) + /vc-* commands
// @version 2.0.0
// @author Shamil (port of D3SOX & nickwoah's VoiceChatUtilities)
// @permissions gateway discord

const settings = phoenix.settings.define({
  waitAfter: {
    type: "number",
    title: "Actions before pause (rate-limit, 1-20)",
    description: "Amount of API actions to perform before waiting to avoid rate limits",
    default: 5,
  },
  waitSeconds: {
    type: "number",
    title: "Pause duration in seconds (0.5-10)",
    description: "Time to wait between batches of actions",
    default: 2,
  },
  includeSelf: {
    type: "switch",
    title: "Include yourself in Disconnect / Mute / Deafen",
    description: "Move all always includes you (matching Vencord)",
    default: false,
  },
  hideWhenEmpty: {
    type: "switch",
    title: "Hide menu on empty voice channels",
    description: "Only show Voice Tools when at least 1 person is in the voice channel",
    default: true,
  },
});

const channels = new Map(); // channelId -> { id, guildId, name, type, position }
const voice = new Map();    // userId -> { channelId, guildId, mute, deaf }
let hasSeenVoiceData = false;
let myId = null;
const unsubs = [];

function clampNum(v, lo, hi, fallback) {
  const n = Number(v);
  if (!Number.isFinite(n)) return fallback;
  return Math.max(lo, Math.min(hi, n));
}

function isVoiceType(t) {
  return t === 2 || t === 13;
}

function upsertChannel(ch, fallbackGuildId) {
  if (!ch || !ch.id) return;
  const id = String(ch.id);
  const prev = channels.get(id);
  const guildId = String(ch.guild_id ?? fallbackGuildId ?? prev?.guildId ?? "");
  const name = String(ch.name ?? prev?.name ?? id);
  const type = ch.type !== undefined ? Number(ch.type) : (prev?.type ?? -1);
  const position = ch.position !== undefined ? Number(ch.position) : (prev?.position ?? 0);
  channels.set(id, { id, guildId, name, type, position });
}

function applyVoiceState(s, fallbackGuildId) {
  if (!s || !s.user_id) return;
  hasSeenVoiceData = true;
  const uid = String(s.user_id);
  if (s.channel_id) {
    const chId = String(s.channel_id);
    const gid = String(s.guild_id ?? fallbackGuildId ?? channels.get(chId)?.guildId ?? "");
    voice.set(uid, {
      channelId: chId,
      guildId: gid,
      mute: Boolean(s.mute),
      deaf: Boolean(s.deaf),
    });
  } else {
    voice.delete(uid);
  }
}

function ingestGuild(g) {
  if (!g || !g.id) return;
  const gid = String(g.id);
  const list = g.channels ?? g.properties?.channels;
  if (Array.isArray(list)) {
    for (const ch of list) upsertChannel(ch, gid);
  }
  if (Array.isArray(g.voice_states)) {
    for (const s of g.voice_states) applyVoiceState(s, gid);
  }
}

function removeGuild(guildId) {
  const gid = String(guildId || "");
  if (!gid) return;
  for (const [uid, st] of voice.entries()) {
    if (st.guildId === gid) voice.delete(uid);
  }
  for (const [cid, ch] of channels.entries()) {
    if (ch.guildId === gid) channels.delete(cid);
  }
}

function getChannelMembers(channelId, includeSelf) {
  const cid = String(channelId || "");
  const out = [];
  for (const [uid, st] of voice.entries()) {
    if (st.channelId !== cid) continue;
    if (!includeSelf && myId && uid === myId) continue;
    out.push({ id: uid, guildId: st.guildId || channels.get(cid)?.guildId || "", mute: st.mute, deaf: st.deaf });
  }
  return out;
}

function getGuildVoiceTargets(channelId) {
  const src = channels.get(String(channelId || ""));
  let gid = src?.guildId || "";
  if (!gid) {
    const m = getChannelMembers(channelId, true)[0];
    if (m) gid = m.guildId;
  }
  if (!gid) return [];
  const targets = [];
  for (const ch of channels.values()) {
    if (ch.guildId === gid && isVoiceType(ch.type) && ch.id !== String(channelId)) {
      targets.push(ch);
    }
  }
  targets.sort((a, b) => (a.position - b.position) || a.name.localeCompare(b.name));
  return targets;
}

function getStateStats(channelId) {
  const allUsers = getChannelMembers(channelId, true);
  const targets = getChannelMembers(channelId, Boolean(settings.includeSelf));
  const othersCount = allUsers.filter((m) => !myId || m.id !== myId).length;
  const mutedCount = targets.filter((m) => m.mute).length;
  const deafCount = targets.filter((m) => m.deaf).length;
  const allMuted = targets.length > 0 && mutedCount === targets.length;
  const allDeaf = targets.length > 0 && deafCount === targets.length;
  return { allUsers, targets, othersCount, mutedCount, deafCount, allMuted, allDeaf };
}

async function patchMember(guildId, userId, body) {
  const url = `/guilds/${guildId}/members/${userId}`;
  let res = await phoenix.discord.patch(url, body);
  if (res.status === 429) {
    let waitMs = 2000;
    try {
      const data = await res.json();
      const ra = Number(data?.retry_after);
      if (Number.isFinite(ra) && ra > 0) waitMs = Math.ceil(ra * 1000) + 100;
    } catch (_) {}
    await phoenix.sleep(waitMs);
    res = await phoenix.discord.patch(url, body);
  }
  return res;
}

async function sendPatch(channelId, body, bypassSelf, actionLabel, ctxReply) {
  const reply = (msg) => {
    if (typeof ctxReply === "function") ctxReply(msg);
    else phoenix.ui.toast(msg);
  };

  const includeSelf = Boolean(bypassSelf) || Boolean(settings.includeSelf);
  const list = getChannelMembers(channelId, includeSelf);
  if (list.length === 0) {
    reply("Никого нет в голосовом канале");
    return { done: 0, total: 0 };
  }

  const waitAfter = Math.round(clampNum(settings.waitAfter, 1, 20, 5));
  const waitMs = Math.round(clampNum(settings.waitSeconds, 0.5, 10, 2) * 1000);

  let done = 0;
  for (let i = 0; i < list.length; i++) {
    const m = list[i];
    if (!m.guildId) continue;
    const res = await patchMember(m.guildId, m.id, body);
    if (res.status === 403) {
      reply(`Нет прав (${done}/${list.length})`);
      return { done, total: list.length };
    }
    if (res.ok) done++;
    if (waitAfter > 0 && (i + 1) % waitAfter === 0 && i + 1 < list.length) {
      await phoenix.sleep(waitMs);
    }
  }

  reply(`${actionLabel}: ${done}/${list.length}`);
  return { done, total: list.length };
}

function mentionVoiceUsers(channelId, ctxReply) {
  const reply = (msg) => {
    if (typeof ctxReply === "function") ctxReply(msg);
    else phoenix.ui.toast(msg);
  };

  const seen = new Set();
  const mentions = [];
  for (const m of getChannelMembers(channelId, false)) {
    if (seen.has(m.id)) continue;
    seen.add(m.id);
    mentions.push(`<@${m.id}>`);
  }
  if (mentions.length === 0) {
    reply("В войсе никого нет кроме тебя");
    return;
  }

  const text = `${mentions.join(" ")} `;
  if (typeof phoenix.ui?.insertComposer === "function") {
    try {
      phoenix.ui.insertComposer(text);
      reply(`Вставлено ${mentions.length} упоминаний`);
      return;
    } catch (_) {}
  }
  try {
    if (typeof phoenix.ui?.copy === "function") phoenix.ui.copy(text);
  } catch (_) {}
  reply(`Скопировано ${mentions.length} упоминаний (Ctrl+V в чат)`);
}

async function moveAllInteractive(channelId) {
  const targets = getGuildVoiceTargets(channelId);
  if (targets.length === 0) {
    phoenix.ui.toast("На сервере нет других голосовых каналов");
    return;
  }
  const pick = await phoenix.ui.choose({
    title: "Move all to…",
    message: "Выберите канал для переноса всех участников",
    options: targets.map((c) => c.name),
  });
  if (typeof pick === "number" && pick >= 0 && pick < targets.length) {
    const dst = targets[pick];
    await sendPatch(channelId, { channel_id: dst.id }, true, `Move all → ${dst.name}`);
  }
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

onGw(["ready", "READY"], (d) => {
  if (d?.user?.id) myId = String(d.user.id);
  if (Array.isArray(d?.guilds)) {
    for (const g of d.guilds) ingestGuild(g);
  }
});

onGw(["readySupplemental", "READY_SUPPLEMENTAL"], (d) => {
  if (Array.isArray(d?.guilds)) {
    for (const g of d.guilds) {
      const gid = g?.id ? String(g.id) : "";
      if (gid && Array.isArray(g.voice_states)) {
        for (const s of g.voice_states) applyVoiceState(s, gid);
      }
    }
  }
});

onGw(["guildCreate", "GUILD_CREATE"], (g) => ingestGuild(g));
onGw(["guildDelete", "GUILD_DELETE"], (g) => removeGuild(g?.id));
onGw(["channelCreate", "CHANNEL_CREATE"], (ch) => upsertChannel(ch));
onGw(["channelUpdate", "CHANNEL_UPDATE"], (ch) => upsertChannel(ch));

onGw(["channelDelete", "CHANNEL_DELETE"], (ch) => {
  if (!ch?.id) return;
  const cid = String(ch.id);
  channels.delete(cid);
  for (const [uid, st] of voice.entries()) {
    if (st.channelId === cid) voice.delete(uid);
  }
});

onGw(["voiceStateUpdate", "VOICE_STATE_UPDATE"], (s) => applyVoiceState(s));

onGw(["voiceStateUpdateBatch", "VOICE_STATE_UPDATE_BATCH"], (d) => {
  const list = Array.isArray(d?.voice_states) ? d.voice_states : (Array.isArray(d) ? d : []);
  const gid = d?.guild_id ? String(d.guild_id) : "";
  for (const s of list) applyVoiceState(s, gid);
});

function handlePassiveUpdate(d) {
  if (!d) return;
  const gid = d.guild_id ? String(d.guild_id) : "";
  if (Array.isArray(d.channels)) {
    for (const ch of d.channels) upsertChannel(ch, gid);
  }
  if (Array.isArray(d.removed_voice_states)) {
    hasSeenVoiceData = true;
    for (const uid of d.removed_voice_states) voice.delete(String(uid));
  }
  if (Array.isArray(d.updated_voice_states)) {
    for (const s of d.updated_voice_states) applyVoiceState(s, gid);
  }
}

onGw(["passiveUpdateV2", "PASSIVE_UPDATE_V2"], handlePassiveUpdate);
onGw(["passiveUpdateV1", "PASSIVE_UPDATE_V1"], handlePassiveUpdate);

async function preloadFromStores() {
  if (!phoenix.stores || typeof phoenix.stores.sql !== "function") return;

  try {
    const chRows = await phoenix.stores.sql("SELECT CAST(v AS TEXT) AS v FROM channels LIMIT 9500");
    if (Array.isArray(chRows)) {
      for (const row of chRows) {
        try {
          if (!row?.v) continue;
          upsertChannel(JSON.parse(row.v));
        } catch (_) {}
      }
    }
  } catch (_) {}

  try {
    const gRows = await phoenix.stores.sql("SELECT CAST(v AS TEXT) AS v FROM guilds LIMIT 500");
    if (Array.isArray(gRows)) {
      for (const row of gRows) {
        try {
          if (!row?.v) continue;
          ingestGuild(JSON.parse(row.v));
        } catch (_) {}
      }
    }
  } catch (_) {}
}

if (typeof phoenix.ui?.addMenuAction === "function") {
  const removeMenu = phoenix.ui.addMenuAction({
    target: "channel",
    label: "Voice Tools",
    icon: "VoiceNormal",
    priority: 10,
    visible(ctx) {
      const cid = String(ctx?.channelId || ctx?.id || "");
      const ch = channels.get(cid);
      if (!ch || !isVoiceType(ch.type)) return false;
      if (hasSeenVoiceData && settings.hideWhenEmpty && getChannelMembers(cid, true).length === 0) {
        return false;
      }
      return true;
    },
    relabel(ctx) {
      const cid = String(ctx?.channelId || ctx?.id || "");
      const st = getStateStats(cid);
      return [
        {
          label: st.othersCount > 0 ? `Mention all Users (${st.othersCount})` : "Mention all Users",
          icon: "At",
          danger: false,
        },
        {
          label: st.targets.length > 0 ? `Disconnect all (${st.targets.length})` : "Disconnect all",
          icon: "VoiceX",
          danger: true,
        },
        {
          label: st.allMuted
            ? "☑ Mute all (все в муте)"
            : (st.mutedCount > 0 ? `☐ Mute all (${st.mutedCount}/${st.targets.length})` : "☐ Mute all"),
          icon: st.allMuted ? "CheckmarkSmallBold" : "MicrophoneSlash",
          danger: false,
        },
        {
          label: st.mutedCount > 0 ? `Unmute all (${st.mutedCount})` : "Unmute all",
          icon: "Microphone",
          danger: false,
        },
        {
          label: st.allDeaf
            ? "☑ Deafen all (все заглушены)"
            : (st.deafCount > 0 ? `☐ Deafen all (${st.deafCount}/${st.targets.length})` : "☐ Deafen all"),
          icon: st.allDeaf ? "CheckmarkSmallBold" : "HeadphonesSlash",
          danger: false,
        },
        {
          label: st.deafCount > 0 ? `Undeafen all (${st.deafCount})` : "Undeafen all",
          icon: "Headphones",
          danger: false,
        },
        {
          label: "Move all…",
          icon: "GroupArrowRight",
          danger: false,
        },
      ];
    },
    children: [
      {
        label: "Mention all Users",
        icon: "At",
        onPress(ctx) {
          mentionVoiceUsers(String(ctx?.channelId || ctx?.id || ""));
        },
      },
      {
        label: "Disconnect all",
        icon: "VoiceX",
        danger: true,
        onPress(ctx) {
          sendPatch(String(ctx?.channelId || ctx?.id || ""), { channel_id: null }, false, "Disconnect all")
            .catch((e) => phoenix.ui.toast(`Failed: ${e?.message ?? e}`));
        },
      },
      {
        label: "Mute all",
        icon: "MicrophoneSlash",
        onPress(ctx) {
          const cid = String(ctx?.channelId || ctx?.id || "");
          const st = getStateStats(cid);
          const nextMute = !st.allMuted;
          sendPatch(cid, { mute: nextMute }, false, nextMute ? "Mute all" : "Unmute all")
            .catch((e) => phoenix.ui.toast(`Failed: ${e?.message ?? e}`));
        },
      },
      {
        label: "Unmute all",
        icon: "Microphone",
        onPress(ctx) {
          sendPatch(String(ctx?.channelId || ctx?.id || ""), { mute: false }, false, "Unmute all")
            .catch((e) => phoenix.ui.toast(`Failed: ${e?.message ?? e}`));
        },
      },
      {
        label: "Deafen all",
        icon: "HeadphonesSlash",
        onPress(ctx) {
          const cid = String(ctx?.channelId || ctx?.id || "");
          const st = getStateStats(cid);
          const nextDeaf = !st.allDeaf;
          sendPatch(cid, { deaf: nextDeaf }, false, nextDeaf ? "Deafen all" : "Undeafen all")
            .catch((e) => phoenix.ui.toast(`Failed: ${e?.message ?? e}`));
        },
      },
      {
        label: "Undeafen all",
        icon: "Headphones",
        onPress(ctx) {
          sendPatch(String(ctx?.channelId || ctx?.id || ""), { deaf: false }, false, "Undeafen all")
            .catch((e) => phoenix.ui.toast(`Failed: ${e?.message ?? e}`));
        },
      },
      {
        label: "Move all…",
        icon: "GroupArrowRight",
        onPress(ctx) {
          moveAllInteractive(String(ctx?.channelId || ctx?.id || ""))
            .catch((e) => phoenix.ui.toast(`Failed: ${e?.message ?? e}`));
        },
      },
    ],
  });
  unsubs.push(removeMenu);
}

const CMD_ACTIONS = {
  "vc-disconnect-all": { verb: "Disconnect all", body: () => ({ channel_id: null }) },
  "vc-mute-all": { verb: "Mute all", body: () => ({ mute: true }) },
  "vc-unmute-all": { verb: "Unmute all", body: () => ({ mute: false }) },
  "vc-deafen-all": { verb: "Deafen all", body: () => ({ deaf: true }) },
  "vc-undeafen-all": { verb: "Undeafen all", body: () => ({ deaf: false }) },
  "vc-move-all": { verb: "Move all", body: (target) => ({ channel_id: target }), needsTarget: true, bypassSelf: true },
};

async function runCmd(name, args, ctx) {
  const action = CMD_ACTIONS[name];
  const words = String(args || "").trim().split(/\s+/).filter(Boolean);
  const target = action.needsTarget ? words.pop() : null;
  if (action.needsTarget && !/^\d{15,22}$/.test(target ?? "")) {
    return ctx.reply(`Usage: /${name} [from channel id] <to channel id>`);
  }
  const channelId = words[0] ?? voice.get(myId ?? ctx.currentUserId)?.channelId;
  if (!channelId) return ctx.reply("Join a voice channel first, or give its ID");
  await sendPatch(
    channelId,
    action.body(target),
    Boolean(action.bypassSelf),
    action.verb,
    (msg) => ctx.reply(msg)
  );
}

for (const [name, action] of Object.entries(CMD_ACTIONS)) {
  phoenix.commands.register({
    name,
    description: `${action.verb} everyone in your voice channel${action.needsTarget ? ": /vc-move-all <to channel id>" : ""}`,
    execute(args, ctx) {
      runCmd(name, args, ctx).catch((err) => ctx.reply(`Failed: ${err?.message ?? err}`));
    },
  });
}

phoenix.commands.register({
  name: "vc-mention-all",
  description: "Mention everyone in your voice channel",
  execute(args, ctx) {
    const word = String(args || "").trim().split(/\s+/).filter(Boolean)[0];
    const channelId = word ?? voice.get(myId ?? ctx.currentUserId)?.channelId;
    if (!channelId) return ctx.reply("Join a voice channel first, or give its ID");
    mentionVoiceUsers(channelId, (msg) => ctx.reply(msg));
  },
});

phoenix.onUnload(() => {
  for (const u of unsubs) {
    try { if (typeof u === "function") u(); } catch (_) {}
  }
  unsubs.length = 0;
});

(async () => {
  try {
    const me = await phoenix.discord.me();
    if (me?.id) myId = String(me.id);
  } catch (_) {}
  await preloadFromStores();
})();
