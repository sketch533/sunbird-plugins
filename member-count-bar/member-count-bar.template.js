// @description Shows online, total members, and active voice count at the top of the Member List (like Vencord MemberCount)
// @version 2.0.0
// @author Shamil
// @platform windows-x86_64
// @permissions gateway discord native

const NATIVE_SHA256 = "__SHA256__";
const NATIVE_URL = "__NATIVE_URL__";

let libId = null;
let alive = true;
let currentGuildId = "0";
let currentChannelId = "";
let lastSentPayload = "";
let fetchAllInFlight = false;
let lastFetchAllAt = 0;

const guildCounts = new Map();       // guildId -> { total, online, listOnline, fetchedAt }
const guildVoiceUsers = new Map();   // guildId -> Map<userId, channelId>
const userVoiceGuild = new Map();    // userId -> guildId
const channelToGuild = new Map();    // channelId -> guildId
const channelLookups = new Set();
const guildLookups = new Set();
const unsubs = [];

const gwStats = {
  ready: 0,
  readySup: 0,
  gc: 0,
  pv2: 0,
  vsu: 0,
  vsub: 0,
  mlu: 0,
  hooked: [],
};

const settings = phoenix.settings.define({
  enabled: {
    type: "switch",
    title: "Show Member Count in Member List",
    description: "Displays online, total, and voice counts at the top of the server member list",
    default: true,
    onChange: () => pushConfig(),
  },
  voiceActivity: {
    type: "switch",
    title: "Show Voice Activity Count",
    description: "Displays how many members are currently in voice channels",
    default: true,
    onChange: () => {
      pushConfig();
      pushCounts(true);
    },
  },
  showStatus: {
    type: "button",
    title: "Check hook status",
    onPress: () => {
      if (libId === null || !phoenix.native) {
        phoenix.ui.toast("MemberCountBar: native DLL not loaded");
        return;
      }
      const st = phoenix.native.call(libId, "mc_status", "") || "(empty)";
      const fullSt = `${st} | gw rs=${gwStats.readySup} pv2=${gwStats.pv2} vsu=${gwStats.vsu} vsub=${gwStats.vsub} mlu=${gwStats.mlu}`;
      phoenix.log.info("[member-count-bar]", fullSt, "hooked=", gwStats.hooked.join(","));
      phoenix.ui.toast(fullSt);
    },
  },
});

function formatGrouped(num) {
  if (!Number.isFinite(num) || num < 0) return "";
  return String(Math.floor(num)).replace(/\B(?=(\d{3})+(?!\d))/g, " ");
}

function getOrCreateEntry(gid) {
  let e = guildCounts.get(gid);
  if (!e) {
    e = { total: null, online: null, listOnline: null, fetchedAt: 0 };
    guildCounts.set(gid, e);
  }
  return e;
}

function getOrCreateVoiceMap(gid) {
  let m = guildVoiceUsers.get(gid);
  if (!m) {
    m = new Map();
    guildVoiceUsers.set(gid, m);
  }
  return m;
}

function clearGuildVoiceMap(gid) {
  const m = guildVoiceUsers.get(gid);
  if (m) {
    for (const uid of m.keys()) {
      if (userVoiceGuild.get(uid) === gid) {
        userVoiceGuild.delete(uid);
      }
    }
    m.clear();
    guildVoiceUsers.delete(gid);
  }
}

function removeVoiceUser(gid, uid) {
  const m = guildVoiceUsers.get(gid);
  if (m) m.delete(uid);
  if (userVoiceGuild.get(uid) === gid) {
    userVoiceGuild.delete(uid);
  }
}

function ingestVoiceStatesFull(gid, list) {
  clearGuildVoiceMap(gid);
  if (!Array.isArray(list) || list.length === 0) return;
  const m = getOrCreateVoiceMap(gid);
  for (const vs of list) {
    if (!vs || !vs.user_id || !vs.channel_id) continue;
    const uid = String(vs.user_id);
    const chId = String(vs.channel_id);
    const oldGid = userVoiceGuild.get(uid);
    if (oldGid && oldGid !== gid) {
      const oldMap = guildVoiceUsers.get(oldGid);
      if (oldMap) oldMap.delete(uid);
    }
    m.set(uid, chId);
    userVoiceGuild.set(uid, gid);
  }
}

function applyVoiceState(fallbackGid, vs) {
  if (!vs || !vs.user_id) return "";
  const uid = String(vs.user_id);
  const gid = String(vs.guild_id ?? fallbackGid ?? userVoiceGuild.get(uid) ?? "");
  if (!gid) return "";

  if (vs.channel_id) {
    const chId = String(vs.channel_id);
    const oldGid = userVoiceGuild.get(uid);
    if (oldGid && oldGid !== gid) {
      const oldMap = guildVoiceUsers.get(oldGid);
      if (oldMap) oldMap.delete(uid);
    }
    getOrCreateVoiceMap(gid).set(uid, chId);
    userVoiceGuild.set(uid, gid);
  } else {
    removeVoiceUser(gid, uid);
  }
  return gid;
}

function pushConfig() {
  if (libId === null || !phoenix.native) return;
  const en = settings.enabled ? 1 : 0;
  const va = settings.voiceActivity ? 1 : 0;
  try { phoenix.native.call(libId, "mc_set_config", `${en},${va}`); } catch (_) {}
}

function pushCounts(force) {
  if (!alive || libId === null || !phoenix.native) return;
  const gid = /^\d{15,20}$/.test(currentGuildId) ? currentGuildId : "0";
  const e = gid !== "0" ? guildCounts.get(gid) : null;
  const totalStr = e && Number.isFinite(e.total) ? formatGrouped(e.total) : "";
  const rawOnline = (e && Number.isFinite(e.listOnline)) ? e.listOnline : (e && Number.isFinite(e.online) ? e.online : null);
  const onlineStr = rawOnline !== null ? formatGrouped(rawOnline) : "?";
  const vcMap = gid !== "0" ? guildVoiceUsers.get(gid) : null;
  const vcCount = vcMap ? vcMap.size : 0;

  const payload = `${gid}\t${onlineStr}\t${totalStr}\t${vcCount}`;
  if (!force && payload === lastSentPayload) return;
  lastSentPayload = payload;
  try { phoenix.native.call(libId, "mc_set_counts", payload); } catch (_) {}
}

function ingestGuild(g) {
  if (!g || !g.id) return;
  const gid = String(g.id);
  const e = getOrCreateEntry(gid);
  const mc = Number(g.member_count ?? g.approximate_member_count);
  if (Number.isFinite(mc) && mc >= 0) e.total = mc;
  const oc = Number(g.approximate_presence_count ?? g.online_count);
  if (Number.isFinite(oc) && oc >= 0) e.online = oc;

  if (Array.isArray(g.channels)) {
    for (const c of g.channels) {
      if (c && c.id) channelToGuild.set(String(c.id), gid);
    }
  }
  if (Array.isArray(g.voice_states)) {
    ingestVoiceStatesFull(gid, g.voice_states);
  }
}

function onGw(names, fn) {
  for (const n of names) {
    const sig = phoenix.gateway[n];
    if (sig) {
      gwStats.hooked.push(n);
      unsubs.push(phoenix.on(sig, fn));
      break;
    }
  }
}

onGw(["ready", "READY"], (d) => {
  gwStats.ready++;
  if (Array.isArray(d?.guilds)) {
    for (const g of d.guilds) ingestGuild(g);
    pushCounts(false);
  }
});

onGw(["readySupplemental", "READY_SUPPLEMENTAL"], (d) => {
  gwStats.readySup++;
  if (Array.isArray(d?.guilds)) {
    for (const g of d.guilds) {
      if (g?.id && Array.isArray(g.voice_states)) {
        ingestVoiceStatesFull(String(g.id), g.voice_states);
      }
    }
    pushCounts(false);
  }
});

onGw(["guildCreate", "GUILD_CREATE"], (g) => {
  gwStats.gc++;
  ingestGuild(g);
  if (g?.id && String(g.id) === currentGuildId) pushCounts(false);
});

onGw(["guildDelete", "GUILD_DELETE"], (d) => {
  if (!d?.id) return;
  const gid = String(d.id);
  clearGuildVoiceMap(gid);
  if (gid === currentGuildId) pushCounts(false);
});

onGw(["guildMemberListUpdate", "GUILD_MEMBER_LIST_UPDATE"], (d) => {
  gwStats.mlu++;
  if (!d?.guild_id) return;
  const gid = String(d.guild_id);
  const e = getOrCreateEntry(gid);
  if (Number.isFinite(Number(d.member_count))) e.total = Number(d.member_count);
  if (Array.isArray(d.groups) && d.groups.length > 0 && d.groups[0]?.id !== "unknown") {
    let sum = 0;
    for (const grp of d.groups) {
      if (grp && grp.id !== "offline" && Number.isFinite(Number(grp.count))) {
        sum += Number(grp.count);
      }
    }
    e.listOnline = sum;
  } else if (Number.isFinite(Number(d.online_count))) {
    e.online = Number(d.online_count);
  }
  if (gid === currentGuildId) pushCounts(false);
});

function handlePassiveUpdate(d) {
  gwStats.pv2++;
  if (!d?.guild_id) return;
  const gid = String(d.guild_id);
  const hasDelta = Array.isArray(d.updated_voice_states) || Array.isArray(d.removed_voice_states);
  if (hasDelta) {
    if (Array.isArray(d.updated_voice_states)) {
      for (const vs of d.updated_voice_states) {
        applyVoiceState(gid, vs);
      }
    }
    if (Array.isArray(d.removed_voice_states)) {
      for (const rem of d.removed_voice_states) {
        const uid = (typeof rem === "string" || typeof rem === "number")
          ? String(rem)
          : String(rem?.user_id ?? "");
        if (uid) removeVoiceUser(gid, uid);
      }
    }
  } else if (Array.isArray(d.voice_states)) {
    ingestVoiceStatesFull(gid, d.voice_states);
  }
  if (gid === currentGuildId) pushCounts(false);
}

onGw(["passiveUpdateV2", "PASSIVE_UPDATE_V2"], handlePassiveUpdate);
onGw(["passiveUpdateV1", "PASSIVE_UPDATE_V1"], handlePassiveUpdate);

onGw(["voiceStateUpdate", "VOICE_STATE_UPDATE"], (d) => {
  gwStats.vsu++;
  if (!d?.user_id) return;
  const uid = String(d.user_id);
  const prevGid = userVoiceGuild.get(uid) || "";
  const targetGid = applyVoiceState(d.guild_id, d);
  if (targetGid === currentGuildId || prevGid === currentGuildId) {
    pushCounts(false);
  }
});

onGw(["voiceStateUpdateBatch", "VOICE_STATE_UPDATE_BATCH"], (d) => {
  gwStats.vsub++;
  const items = Array.isArray(d) ? d : (Array.isArray(d?.voice_states) ? d.voice_states : []);
  if (items.length === 0) return;
  const fallbackGid = d?.guild_id;
  let touchedCurrent = false;
  for (const vs of items) {
    if (!vs?.user_id) continue;
    const prevGid = userVoiceGuild.get(String(vs.user_id)) || "";
    const gid = applyVoiceState(fallbackGid, vs);
    if (gid === currentGuildId || prevGid === currentGuildId) {
      touchedCurrent = true;
    }
  }
  if (touchedCurrent) pushCounts(false);
});

onGw(["channelDelete", "CHANNEL_DELETE"], (d) => {
  if (!d?.guild_id || !d?.id) return;
  const gid = String(d.guild_id);
  const delCh = String(d.id);
  const m = guildVoiceUsers.get(gid);
  if (!m) return;
  let changed = false;
  for (const [uid, chId] of m.entries()) {
    if (chId === delCh) {
      m.delete(uid);
      if (userVoiceGuild.get(uid) === gid) userVoiceGuild.delete(uid);
      changed = true;
    }
  }
  if (changed && gid === currentGuildId) pushCounts(false);
});

onGw(["MESSAGE_CREATE", "messageCreate"], (m) => {
  if (m?.channel_id && m?.guild_id) {
    channelToGuild.set(String(m.channel_id), String(m.guild_id));
  }
});

async function ensureSingleGuildCounts(gid) {
  if (!gid || gid === "0" || guildLookups.has(gid)) return;
  const cur = guildCounts.get(gid);
  if (cur && Number.isFinite(cur.total) && Number.isFinite(cur.online) && Date.now() - cur.fetchedAt < 120000) {
    return;
  }
  guildLookups.add(gid);
  try {
    const res = await phoenix.discord.get(`/guilds/${gid}?with_counts=true`);
    if (res.ok) {
      const g = await res.json();
      const e = getOrCreateEntry(gid);
      const mc = Number(g?.approximate_member_count ?? g?.member_count);
      const oc = Number(g?.approximate_presence_count);
      if (Number.isFinite(mc)) e.total = mc;
      if (Number.isFinite(oc)) e.online = oc;
      e.fetchedAt = Date.now();
      if (gid === currentGuildId) pushCounts(false);
    }
  } catch (_) {}
  guildLookups.delete(gid);
}

async function fetchAllGuildCounts() {
  if (fetchAllInFlight || !alive) return;
  fetchAllInFlight = true;
  try {
    let after = "";
    for (let page = 0; page < 10 && alive; page++) {
      const q = `/users/@me/guilds?with_counts=true&limit=200${after ? `&after=${after}` : ""}`;
      const res = await phoenix.discord.get(q);
      if (!res.ok) break;
      const list = await res.json();
      if (!Array.isArray(list) || list.length === 0) break;
      const now = Date.now();
      for (const g of list) {
        if (!g?.id) continue;
        const gid = String(g.id);
        const e = getOrCreateEntry(gid);
        const mc = Number(g.approximate_member_count);
        const oc = Number(g.approximate_presence_count);
        if (Number.isFinite(mc)) e.total = mc;
        if (Number.isFinite(oc)) e.online = oc;
        e.fetchedAt = now;
      }
      if (list.length < 200) break;
      after = String(list[list.length - 1].id);
    }
    lastFetchAllAt = Date.now();
    pushCounts(false);
  } catch (_) {}
  fetchAllInFlight = false;
}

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

try {
  unsubs.push(
    phoenix.discord.onResponse(
      { method: "GET", pathPrefix: "/channels/", pathIncludes: "/messages" },
      async (res) => {
        try {
          if (res.status < 200 || res.status >= 300) return;
          const m = String(res.path || res.url || "").match(/\/channels\/(\d{15,20})\/messages/);
          if (m) {
            const chId = m[1];
            currentChannelId = chId;
            const gid = await resolveChannelGuild(chId);
            if (gid) {
              currentGuildId = gid;
              pushCounts(false);
              ensureSingleGuildCounts(gid);
            }
          }
        } catch (_) {}
      }
    )
  );
} catch (_) {}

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

  if (/^\d{15,20}$/.test(chId)) currentChannelId = chId;
  if (/^\d{15,20}$/.test(gid) && gid !== currentGuildId) {
    currentGuildId = gid;
    pushCounts(false);
    ensureSingleGuildCounts(gid);
  }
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
    phoenix.log.info("[member-count-bar] waiting for native permission acceptance...");
    return;
  }
  try {
    libId = await phoenix.native.load(NATIVE_URL, NATIVE_SHA256);
    pushConfig();
    fetchAllGuildCounts();
    await syncActivePlace();
    pushCounts(true);

    while (alive) {
      await phoenix.sleep(500);
      if (!alive) break;
      await syncActivePlace();
      if (Date.now() - lastFetchAllAt >= 120000) {
        fetchAllGuildCounts();
      }
    }
  } catch (e) {
    phoenix.log.error("[member-count-bar] init failed:", e);
  }
})();
