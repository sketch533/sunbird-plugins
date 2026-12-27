// @description Shows user avatars and role icons inside mentions (like Vencord MentionAvatars)
// @version 2.0.0
// @author Shamil
// @platform windows-x86_64
// @permissions gateway discord native

const NATIVE_SHA256 = "__SHA256__";
const NATIVE_URL = "__NATIVE_URL__";

let libId = null;
let alive = true;
let currentGuildId = "0";

const seenUsers = new Map();        // uid -> "hash|def"
const seenGuildUsers = new Map();   // "gid:uid" -> hash
const seenRoles = new Map();        // rid -> hash
const channelToGuild = new Map();   // channelId -> guildId
const channelLookups = new Set();

const pendingUsers = [];
const pendingGuildUsers = [];
const pendingRoles = [];
const unsubs = [];

const settings = phoenix.settings.define({
  enabled: {
    type: "switch",
    title: "Show User Avatars in Mentions",
    description: "Displays circular user avatars inside @user mention pills",
    default: true,
    onChange: () => pushConfig(),
  },
  showRoleIcons: {
    type: "switch",
    title: "Show Role Icons in Mentions",
    description: "Displays role icons inside @role mention pills",
    default: true,
    onChange: () => pushConfig(),
  },
  showDefaultRoleIcon: {
    type: "switch",
    title: "Show Default Icon for Roles Without Custom Icon",
    description: "Displays a fallback role icon when a role has no custom icon set",
    default: true,
    onChange: () => pushConfig(),
  },
  showStatus: {
    type: "button",
    title: "Check hook status",
    onPress: () => {
      if (libId === null || !phoenix.native) {
        phoenix.ui.toast("MentionAvatars: native DLL not loaded");
        return;
      }
      const st = phoenix.native.call(libId, "ma_status", "") || "(empty)";
      phoenix.log.info("[mention-avatars]", st);
      phoenix.ui.toast(st);
    },
  },
});

function cleanField(val) {
  return String(val ?? "").replace(/[\t\r\n]/g, "");
}

function defaultAvatarIndex(uid, discriminator) {
  const disc = String(discriminator ?? "0");
  if (disc && disc !== "0" && /^\d+$/.test(disc)) {
    return Number(disc) % 5;
  }
  try {
    return Number((BigInt(uid) >> 22n) % 6n);
  } catch (_) {
    return 0;
  }
}

function queueUser(uid, avatarHash, discriminator) {
  if (!uid) return;
  const sUid = String(uid);
  if (!/^\d{15,20}$/.test(sUid)) return;
  const h = avatarHash ? cleanField(avatarHash) : "";
  const defIdx = defaultAvatarIndex(sUid, discriminator);
  const keyVal = `${h}|${defIdx}`;
  if (seenUsers.get(sUid) === keyVal) return;
  seenUsers.set(sUid, keyVal);
  pendingUsers.push(`${sUid}\t${h}\t${defIdx}`);
}

function queueGuildAvatar(gid, uid, avatarHash) {
  if (!gid || !uid || !avatarHash) return;
  const sGid = String(gid);
  const sUid = String(uid);
  if (!/^\d{15,20}$/.test(sGid) || !/^\d{15,20}$/.test(sUid)) return;
  const h = cleanField(avatarHash);
  if (!h) return;
  const k = `${sGid}:${sUid}`;
  if (seenGuildUsers.get(k) === h) return;
  seenGuildUsers.set(k, h);
  pendingGuildUsers.push(`${sGid}\t${sUid}\t${h}`);
}

function queueRoleIcon(rid, iconHash) {
  if (!rid || !iconHash) return;
  const sRid = String(rid);
  if (!/^\d{15,20}$/.test(sRid)) return;
  const h = cleanField(iconHash);
  if (!h) return;
  if (seenRoles.get(sRid) === h) return;
  seenRoles.set(sRid, h);
  pendingRoles.push(`${sRid}\t${h}`);
}

function ingestUserObj(u) {
  if (!u || !u.id) return;
  queueUser(u.id, u.avatar, u.discriminator);
}

function ingestMemberObj(gid, m) {
  if (!m) return;
  const uid = m.user?.id || m.user_id;
  if (m.user) ingestUserObj(m.user);
  if (gid && uid && m.avatar) {
    queueGuildAvatar(gid, uid, m.avatar);
  }
}

function ingestMessageObj(m, fallbackGid) {
  if (!m || typeof m !== "object") return;
  const gid = m.guild_id || fallbackGid || (m.channel_id ? channelToGuild.get(String(m.channel_id)) : "");
  if (m.channel_id && m.guild_id) {
    channelToGuild.set(String(m.channel_id), String(m.guild_id));
  }
  if (m.author) ingestUserObj(m.author);
  if (gid && m.member) {
    ingestMemberObj(gid, { ...m.member, user: m.author });
  }
  if (Array.isArray(m.mentions)) {
    for (const u of m.mentions) {
      if (!u) continue;
      ingestUserObj(u);
      if (gid && u.member?.avatar) {
        queueGuildAvatar(gid, u.id, u.member.avatar);
      }
    }
  }
  if (m.referenced_message) {
    ingestMessageObj(m.referenced_message, gid);
  }
}

function ingestGuildObj(g) {
  if (!g || !g.id) return;
  const gid = String(g.id);
  const props = g.properties || g;
  if (Array.isArray(g.channels)) {
    for (const c of g.channels) {
      if (c && c.id) channelToGuild.set(String(c.id), gid);
    }
  }
  const roles = g.roles || props.roles;
  if (Array.isArray(roles)) {
    for (const r of roles) {
      if (r && r.id && r.icon) queueRoleIcon(r.id, r.icon);
    }
  }
  if (Array.isArray(g.members)) {
    for (const m of g.members) ingestMemberObj(gid, m);
  }
}

function flushPending(triggerRedraw) {
  if (!alive || libId === null || !phoenix.native) return false;
  let dirty = false;

  while (pendingUsers.length > 0) {
    const chunk = pendingUsers.splice(0, 400).join("\n");
    try { phoenix.native.call(libId, "ma_put_users", chunk); } catch (_) {}
    dirty = true;
  }
  while (pendingGuildUsers.length > 0) {
    const chunk = pendingGuildUsers.splice(0, 400).join("\n");
    try { phoenix.native.call(libId, "ma_put_guild_avatars", chunk); } catch (_) {}
    dirty = true;
  }
  while (pendingRoles.length > 0) {
    const chunk = pendingRoles.splice(0, 400).join("\n");
    try { phoenix.native.call(libId, "ma_put_roles", chunk); } catch (_) {}
    dirty = true;
  }

  if (dirty && triggerRedraw) {
    try { phoenix.native.call(libId, "ma_redraw", ""); } catch (_) {}
  }
  return dirty;
}

function pushConfig() {
  if (libId === null || !phoenix.native) return;
  const en = settings.enabled ? 1 : 0;
  const ri = settings.showRoleIcons ? 1 : 0;
  const dri = settings.showDefaultRoleIcon ? 1 : 0;
  try { phoenix.native.call(libId, "ma_set_config", `${en},${ri},${dri}`); } catch (_) {}
}

function pushGuild(gid) {
  if (libId === null || !phoenix.native) return;
  const clean = /^\d{15,20}$/.test(gid) ? gid : "0";
  try { phoenix.native.call(libId, "ma_set_guild", clean); } catch (_) {}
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
  if (d?.user) ingestUserObj(d.user);
  if (Array.isArray(d?.users)) {
    for (const u of d.users) ingestUserObj(u);
  }
  if (Array.isArray(d?.guilds)) {
    for (const g of d.guilds) ingestGuildObj(g);
  }
  flushPending(true);
});

onGw(["guildCreate", "GUILD_CREATE"], (g) => {
  ingestGuildObj(g);
  flushPending(true);
});

onGw(["guildUpdate", "GUILD_UPDATE"], (g) => {
  ingestGuildObj(g);
  flushPending(true);
});

onGw(["guildRoleCreate", "GUILD_ROLE_CREATE"], (d) => {
  if (d?.role?.id && d?.role?.icon) {
    queueRoleIcon(d.role.id, d.role.icon);
    flushPending(true);
  }
});

onGw(["guildRoleUpdate", "GUILD_ROLE_UPDATE"], (d) => {
  if (d?.role?.id && d?.role?.icon) {
    queueRoleIcon(d.role.id, d.role.icon);
    flushPending(true);
  }
});

onGw(["guildMemberAdd", "GUILD_MEMBER_ADD"], (d) => {
  ingestMemberObj(d?.guild_id, d);
  flushPending(true);
});

onGw(["guildMemberUpdate", "GUILD_MEMBER_UPDATE"], (d) => {
  ingestMemberObj(d?.guild_id, d);
  flushPending(true);
});

onGw(["guildMemberListUpdate", "GUILD_MEMBER_LIST_UPDATE"], (d) => {
  const gid = d?.guild_id ? String(d.guild_id) : "";
  if (Array.isArray(d?.ops)) {
    for (const op of d.ops) {
      if (op?.item?.member) ingestMemberObj(gid, op.item.member);
      if (Array.isArray(op?.items)) {
        for (const it of op.items) {
          if (it?.member) ingestMemberObj(gid, it.member);
        }
      }
    }
    flushPending(true);
  }
});

onGw(["userUpdate", "USER_UPDATE"], (d) => {
  ingestUserObj(d);
  flushPending(true);
});

onGw(["messageCreate", "MESSAGE_CREATE"], (m) => {
  ingestMessageObj(m, "");
  flushPending(true);
});

onGw(["messageUpdate", "MESSAGE_UPDATE"], (m) => {
  ingestMessageObj(m, "");
  flushPending(true);
});

try {
  unsubs.push(
    phoenix.discord.onResponse(
      { method: "GET", pathPrefix: "/channels/", pathIncludes: "/messages" },
      async (res) => {
        try {
          if (res.status < 200 || res.status >= 300) return;
          const m = String(res.path || res.url || "").match(/\/channels\/(\d{15,20})\/messages/);
          const chId = m ? m[1] : "";
          const gid = chId ? (channelToGuild.get(chId) || "") : "";
          const list = await res.json();
          if (Array.isArray(list)) {
            for (const msg of list) ingestMessageObj(msg, gid);
          } else if (list && typeof list === "object") {
            ingestMessageObj(list, gid);
          }
          flushPending(true);
        } catch (_) {}
      }
    )
  );
} catch (_) {}

async function resolveChannelGuild(chId) {
  if (!chId || !/^\d{15,20}$/.test(chId)) return null;
  const cached = channelToGuild.get(chId);
  if (cached) return cached;
  if (channelLookups.has(chId)) return null;
  channelLookups.add(chId);
  try {
    const res = await phoenix.discord.get(`/channels/${chId}`);
    if (res.ok) {
      const ch = await res.json();
      if (ch?.guild_id) {
        const gid = String(ch.guild_id);
        channelToGuild.set(chId, gid);
        return gid;
      }
    }
  } catch (_) {}
  channelLookups.delete(chId);
  return null;
}

async function syncActivePlace() {
  let gid = "";
  let chId = "";
  try {
    if (typeof phoenix.ui?.currentPlace === "function") {
      const pl = phoenix.ui.currentPlace();
      if (pl) {
        gid = String(pl.guildId ?? pl.guild_id ?? "");
        chId = String(pl.channelId ?? pl.channel_id ?? "");
      }
    }
  } catch (_) {}

  if (!/^\d{15,20}$/.test(gid)) {
    try {
      const st = await phoenix.discord.command("get_state", {});
      if (st) {
        const g = st.guild_id ?? st.selected_guild_id ?? st.guildId ?? "";
        const c = st.channel_id ?? st.selected_channel_id ?? st.channelId ?? "";
        if (/^\d{15,20}$/.test(String(g))) gid = String(g);
        if (!chId && /^\d{15,20}$/.test(String(c))) chId = String(c);
      }
    } catch (_) {}
  }

  if (!/^\d{15,20}$/.test(gid) && /^\d{15,20}$/.test(chId)) {
    const resolved = await resolveChannelGuild(chId);
    if (resolved) gid = resolved;
  }

  const nextGid = /^\d{15,20}$/.test(gid) ? gid : "0";
  if (nextGid !== currentGuildId) {
    currentGuildId = nextGid;
    pushGuild(nextGid);
  }
}

function stripZeroSnowflake(raw) {
  if (!raw) return "";
  const s = String(raw).replace(/^0+/, "");
  return s || "0";
}

async function preloadFromStores() {
  if (!phoenix.stores || typeof phoenix.stores.sql !== "function") return;

  try {
    const uRows = await phoenix.stores.sql("SELECT CAST(v AS TEXT) AS v FROM users LIMIT 9500");
    if (Array.isArray(uRows)) {
      for (const row of uRows) {
        try {
          if (!row?.v) continue;
          const u = JSON.parse(row.v);
          ingestUserObj(u);
        } catch (_) {}
      }
    }
  } catch (_) {}

  try {
    const mRows = await phoenix.stores.sql(
      "SELECT k, CAST(v AS TEXT) AS v FROM members WHERE CAST(v AS TEXT) LIKE '%\"avatar\":\"%' LIMIT 8000"
    );
    if (Array.isArray(mRows)) {
      for (const row of mRows) {
        try {
          if (!row?.k || !row?.v) continue;
          const parts = String(row.k).split(":");
          const gid = parts[0] ? stripZeroSnowflake(parts[0]) : "";
          const m = JSON.parse(row.v);
          const uid = m.user_id || (parts[1] ? stripZeroSnowflake(parts[1]) : "");
          if (gid && uid && m.avatar) queueGuildAvatar(gid, uid, m.avatar);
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
          const g = JSON.parse(row.v);
          ingestGuildObj(g);
        } catch (_) {}
      }
    }
  } catch (_) {}

  flushPending(true);
}

phoenix.onUnload(() => {
  alive = false;
  for (const u of unsubs) {
    try { if (typeof u === "function") u(); } catch (_) {}
  }
  unsubs.length = 0;
  libId = null;
});

(async () => {
  if (!phoenix.native) {
    phoenix.log.info("[mention-avatars] waiting for native permission acceptance...");
    return;
  }
  try {
    libId = await phoenix.native.load(NATIVE_URL, NATIVE_SHA256);
    pushConfig();
    await preloadFromStores();
    await syncActivePlace();

    while (alive) {
      await phoenix.sleep(500);
      if (!alive) break;
      await syncActivePlace();
    }
  } catch (e) {
    phoenix.log.error("[mention-avatars] init failed:", e);
  }
})();
