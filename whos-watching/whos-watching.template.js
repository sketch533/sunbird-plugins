// @description Vencord WhosWatching port: spectators panel under screenshare, hover tooltip with avatars, optional join/leave alerts and /watching
// @version 2.0.2
// @author Shamil (port of Fres & thororen's WhosWatching)
// @platform windows-x86_64
// @permissions gateway discord native

const NATIVE_SHA256 = "__SHA256__";
const NATIVE_URL = "__NATIVE_URL__";

let libId = null;
let alive = true;
let myId = null;
let isStreaming = false;
let activeGuildId = "";
let viewers = [];
const unsubs = [];

const users = new Map();         // id -> { username, globalName, avatar }
const guildMembers = new Map();  // `${guildId}:${userId}` -> { nick, avatar }
const friendNicks = new Map();   // userId -> nickname
const fetchingUsers = new Set();

const settings = phoenix.settings.define({
  showPanel: {
    type: "switch",
    title: "Show spectators under screenshare panel",
    description: "Shows the SPECTATORS header and circular viewer avatars under the voice/screenshare panel",
    default: true,
    onChange: () => pushConfig(),
  },
  alerts: {
    type: "switch",
    title: "Alert when viewers join or leave",
    description: "Shows a notification toast when someone starts or stops watching your stream",
    default: true,
  },
  previewMode: {
    type: "switch",
    title: "Preview panel in voice channel (test viewers)",
    description: "Displays sample viewers when you are not streaming so you can preview the panel and hover card",
    default: false,
    onChange: () => pushState(),
  },
  showStatus: {
    type: "button",
    title: "Check hook status",
    onPress: () => {
      if (libId === null || !phoenix.native) {
        phoenix.ui.toast("WhosWatching: native DLL not loaded");
        return;
      }
      const st = phoenix.native.call(libId, "ww_status", "") || "(empty)";
      phoenix.log.info("[whos-watching]", st);
      phoenix.ui.toast(st);
    },
  },
});

function sanitizeField(s) {
  return String(s || "").replace(/[\t\r\n]+/g, " ").trim();
}

function stripZeroSnowflake(raw) {
  if (!raw) return "";
  const s = String(raw).replace(/^0+/, "");
  return s || "0";
}

function defaultAvatarUrl(id) {
  let idx = 0;
  try {
    if (/^\d+$/.test(String(id))) {
      idx = Number((BigInt(id) >> 22n) % 6n);
    }
  } catch (_) {}
  return `https://cdn.discordapp.com/embed/avatars/${idx}.png`;
}

function ingestUserObj(u) {
  if (!u || !u.id) return;
  const id = String(u.id);
  const prev = users.get(id) || {};
  users.set(id, {
    username: u.username ?? prev.username ?? "",
    globalName: u.global_name ?? u.globalName ?? prev.globalName ?? "",
    avatar: u.avatar !== undefined ? (u.avatar || "") : (prev.avatar || ""),
  });
}

function ingestMemberObj(gid, m) {
  if (!gid || !m) return;
  const u = m.user;
  const uid = String(m.user_id || u?.id || "");
  if (!uid) return;
  if (u) ingestUserObj(u);
  const key = `${gid}:${uid}`;
  const prev = guildMembers.get(key) || {};
  guildMembers.set(key, {
    nick: m.nick !== undefined ? (m.nick || "") : (prev.nick || ""),
    avatar: m.avatar !== undefined ? (m.avatar || "") : (prev.avatar || ""),
  });
}

function getDisplayName(id, guildId) {
  const sid = String(id);
  const fn = friendNicks.get(sid);
  if (fn) return sanitizeField(fn);
  if (guildId) {
    const gm = guildMembers.get(`${guildId}:${sid}`);
    if (gm?.nick) return sanitizeField(gm.nick);
  }
  const u = users.get(sid);
  if (u?.globalName) return sanitizeField(u.globalName);
  if (u?.username) return sanitizeField(u.username);
  return sid;
}

function getAvatarUrl(id, guildId) {
  const sid = String(id);
  if (guildId) {
    const gm = guildMembers.get(`${guildId}:${sid}`);
    if (gm?.avatar) {
      return `https://cdn.discordapp.com/guilds/${guildId}/users/${sid}/avatars/${gm.avatar}.webp?size=80`;
    }
  }
  const u = users.get(sid);
  if (u?.avatar) {
    return `https://cdn.discordapp.com/avatars/${sid}/${u.avatar}.webp?size=80`;
  }
  return defaultAvatarUrl(sid);
}

async function fetchMissingUsers(ids) {
  let updated = false;
  for (const id of ids) {
    const sid = String(id);
    if (users.has(sid) || fetchingUsers.has(sid)) continue;
    fetchingUsers.add(sid);
    try {
      const res = await phoenix.discord.get(`/users/${sid}`);
      if (res.ok) {
        const u = await res.json();
        if (u && u.id) {
          ingestUserObj(u);
          updated = true;
        }
      }
    } catch (_) {}
    fetchingUsers.delete(sid);
  }
  if (updated) pushState();
}

function pushConfig() {
  if (libId === null || !phoenix.native) return;
  const sp = settings.showPanel ? 1 : 0;
  try { phoenix.native.call(libId, "ww_set_config", `${sp},0,12`); } catch (_) {}
}

function buildPreviewViewers() {
  const out = [];
  for (const [id, u] of users.entries()) {
    if (id === myId) continue;
    const name = sanitizeField(friendNicks.get(id) || u.globalName || u.username || id);
    const av = getAvatarUrl(id, "");
    out.push({ id, name, av });
    if (out.length >= 4) break;
  }
  if (out.length === 0) {
    const samples = [
      { id: "100000000000000001", name: "Alice", av: "https://cdn.discordapp.com/embed/avatars/0.png" },
      { id: "100000000000000002", name: "Bob", av: "https://cdn.discordapp.com/embed/avatars/1.png" },
      { id: "100000000000000003", name: "Charlie", av: "https://cdn.discordapp.com/embed/avatars/2.png" },
      { id: "100000000000000004", name: "Dana", av: "https://cdn.discordapp.com/embed/avatars/3.png" },
    ];
    return samples;
  }
  return out;
}

function pushState() {
  if (libId === null || !phoenix.native) return;
  if (isStreaming) {
    const lines = ["1"];
    for (const id of viewers) {
      const name = getDisplayName(id, activeGuildId);
      const av = getAvatarUrl(id, activeGuildId);
      lines.push(`${id}\t${name}\t${av}`);
    }
    try { phoenix.native.call(libId, "ww_set_state", lines.join("\n")); } catch (_) {}
  } else if (settings.previewMode) {
    const lines = ["1"];
    for (const v of buildPreviewViewers()) {
      lines.push(`${v.id}\t${v.name}\t${v.av}`);
    }
    try { phoenix.native.call(libId, "ww_set_state", lines.join("\n")); } catch (_) {}
  } else {
    try { phoenix.native.call(libId, "ww_set_state", "0"); } catch (_) {}
  }
}

function parseStreamKey(key) {
  if (typeof key !== "string" || !myId) return null;
  if (!key.endsWith(`:${myId}`)) return null;
  const parts = key.split(":");
  if (parts[0] === "guild" && parts.length >= 4) {
    return { guildId: parts[1], channelId: parts[2] };
  }
  return { guildId: "", channelId: parts[1] || "" };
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
  if (d?.user?.id) {
    myId = String(d.user.id);
    ingestUserObj(d.user);
  }
  if (Array.isArray(d?.users)) {
    for (const u of d.users) ingestUserObj(u);
  }
  if (Array.isArray(d?.relationships)) {
    for (const r of d.relationships) {
      if (r?.id && r?.nickname) friendNicks.set(String(r.id), String(r.nickname));
      if (r?.user) ingestUserObj(r.user);
    }
  }
  if (Array.isArray(d?.guilds)) {
    for (const g of d.guilds) {
      const gid = g?.id ? String(g.id) : "";
      if (gid && Array.isArray(g.members)) {
        for (const m of g.members) ingestMemberObj(gid, m);
      }
    }
  }
  if (settings.previewMode && !isStreaming) pushState();
});

onGw(["userUpdate", "USER_UPDATE"], (u) => {
  ingestUserObj(u);
  if (isStreaming) pushState();
});

onGw(["guildMemberAdd", "GUILD_MEMBER_ADD"], (d) => {
  ingestMemberObj(d?.guild_id, d);
});

onGw(["guildMemberUpdate", "GUILD_MEMBER_UPDATE"], (d) => {
  ingestMemberObj(d?.guild_id, d);
  if (isStreaming && d?.guild_id === activeGuildId) pushState();
});

onGw(["relationshipAdd", "RELATIONSHIP_ADD"], (d) => {
  if (d?.id && d?.nickname) friendNicks.set(String(d.id), String(d.nickname));
  else if (d?.id) friendNicks.delete(String(d.id));
  if (d?.user) ingestUserObj(d.user);
});

onGw(["relationshipUpdate", "RELATIONSHIP_UPDATE"], (d) => {
  if (d?.id && d?.nickname) friendNicks.set(String(d.id), String(d.nickname));
  else if (d?.id) friendNicks.delete(String(d.id));
  if (isStreaming) pushState();
});

async function handleStreamEvent(p) {
  const info = parseStreamKey(p?.stream_key);
  if (!info || !Array.isArray(p?.viewer_ids)) return;
  const next = p.viewer_ids.map(String).filter((id) => id !== myId);
  const prev = isStreaming ? viewers : [];

  isStreaming = true;
  activeGuildId = info.guildId;
  viewers = next;
  pushState();

  await fetchMissingUsers(next);

  if (settings.alerts) {
    const joined = next.filter((v) => !prev.includes(v));
    const left = prev.filter((v) => !next.includes(v));
    for (const id of joined) {
      phoenix.ui.notify({ title: "Watching your stream", body: getDisplayName(id, activeGuildId) });
    }
    for (const id of left) {
      phoenix.ui.notify({ title: "Stopped watching", body: getDisplayName(id, activeGuildId), durationMs: 3000 });
    }
  }
}

onGw(["streamCreate", "STREAM_CREATE"], handleStreamEvent);
onGw(["streamUpdate", "STREAM_UPDATE"], handleStreamEvent);

onGw(["streamDelete", "STREAM_DELETE"], (p) => {
  if (!parseStreamKey(p?.stream_key)) return;
  isStreaming = false;
  activeGuildId = "";
  viewers = [];
  pushState();
});

onGw(["voiceStateUpdate", "VOICE_STATE_UPDATE"], (p) => {
  if (myId && String(p?.user_id || "") === myId && !p?.channel_id) {
    if (isStreaming) {
      isStreaming = false;
      activeGuildId = "";
      viewers = [];
      pushState();
    }
  }
});

async function preloadFromStores() {
  if (!phoenix.stores || typeof phoenix.stores.sql !== "function") return;

  try {
    const uRows = await phoenix.stores.sql("SELECT CAST(v AS TEXT) AS v FROM users LIMIT 9500");
    if (Array.isArray(uRows)) {
      for (const row of uRows) {
        try {
          if (!row?.v) continue;
          ingestUserObj(JSON.parse(row.v));
        } catch (_) {}
      }
    }
  } catch (_) {}

  try {
    const mRows = await phoenix.stores.sql(
      "SELECT k, CAST(v AS TEXT) AS v FROM members LIMIT 8000"
    );
    if (Array.isArray(mRows)) {
      for (const row of mRows) {
        try {
          if (!row?.k || !row?.v) continue;
          const parts = String(row.k).split(":");
          const gid = parts[0] ? stripZeroSnowflake(parts[0]) : "";
          const m = JSON.parse(row.v);
          const uid = m.user_id || (parts[1] ? stripZeroSnowflake(parts[1]) : "");
          if (gid && uid && (m.nick || m.avatar)) {
            guildMembers.set(`${gid}:${uid}`, {
              nick: m.nick || "",
              avatar: m.avatar || "",
            });
          }
        } catch (_) {}
      }
    }
  } catch (_) {}

  try {
    const rRows = await phoenix.stores.sql("SELECT CAST(v AS TEXT) AS v FROM relationships LIMIT 2000");
    if (Array.isArray(rRows)) {
      for (const row of rRows) {
        try {
          if (!row?.v) continue;
          const r = JSON.parse(row.v);
          if (r?.id && r?.nickname) friendNicks.set(String(r.id), String(r.nickname));
        } catch (_) {}
      }
    }
  } catch (_) {}

  if (settings.previewMode && !isStreaming) pushState();
}

phoenix.commands.register({
  name: "watching",
  description: "Who is watching your stream",
  async execute(_args, ctx) {
    if (!isStreaming || !viewers.length) {
      ctx.reply("Nobody is watching (or you aren't streaming).");
      return;
    }
    await fetchMissingUsers(viewers);
    const names = viewers.map((id) => getDisplayName(id, activeGuildId));
    ctx.reply(`Watching (${names.length}): ${names.join(", ")}`);
  },
});

phoenix.onUnload(() => {
  alive = false;
  for (const u of unsubs) {
    try { if (typeof u === "function") u(); } catch (_) {}
  }
  unsubs.length = 0;
  libId = null;
});

(async () => {
  try {
    const me = await phoenix.discord.me();
    if (me?.id) {
      myId = String(me.id);
      ingestUserObj(me);
    }
  } catch (_) {}

  if (!phoenix.native) {
    phoenix.log.info("[whos-watching] waiting for native permission acceptance...");
    return;
  }

  try {
    libId = await phoenix.native.load(NATIVE_URL, NATIVE_SHA256);
    pushConfig();
    await preloadFromStores();
    pushState();

    while (alive) {
      await phoenix.sleep(150);
      if (!alive || libId === null || !phoenix.native) break;
      try {
        const clk = phoenix.native.call(libId, "ww_poll_click", "");
        if (clk && clk.length > 0) {
          const parts = clk.split("\t");
          const uid = parts[0] || "";
          const name = parts[1] || uid;
          if (uid === "ALL") {
            const list = isStreaming
              ? viewers.map((id) => getDisplayName(id, activeGuildId))
              : (settings.previewMode ? buildPreviewViewers().map((v) => v.name) : []);
            phoenix.ui.toast(
              list.length ? `Spectators (${list.length}): ${list.join(", ")}` : "No spectators"
            );
          } else {
            try { if (uid && phoenix.ui?.copy) phoenix.ui.copy(`<@${uid}>`); } catch (_) {}
            phoenix.ui.toast(`Скопировано: ${name} (<@${uid}>)`);
          }
        }
      } catch (_) {}
    }
  } catch (e) {
    phoenix.log.error("[whos-watching] init failed:", e);
  }
})();
