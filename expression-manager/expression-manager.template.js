// @description Clone custom emojis from messages to your own servers and copy emoji/sticker links
// @version 1.0.0
// @author Shamil (ported from Velacord ExpressionManager)
// @platform windows-x86_64
// @permissions gateway discord http native

const NATIVE_SHA256 = "__SHA256__";
const NATIVE_URL = "__NATIVE_URL__";

const PERM_ADMINISTRATOR = 1n << 3n;
const PERM_MANAGE_EXPRESSIONS = 1n << 30n;
const PERM_CREATE_EXPRESSIONS = 1n << 43n;

let libId = null;
const cleanups = [];

const settings = phoenix.settings.define({
  showStatus: {
    type: "button",
    title: "Check helper status",
    onPress: () => {
      if (libId === null || !phoenix.native) {
        phoenix.ui.toast("ExpressionManager: native DLL not loaded");
        return;
      }
      const st = phoenix.native.call(libId, "em_status", "") || "(empty)";
      phoenix.log.info("[expression-manager]", st);
      phoenix.ui.toast(st);
    },
  },
});

/* ---------------- Parsing Helpers ---------------- */
function emojiUrl(emoji) {
  const ext = emoji.animated ? "gif" : "png";
  return `https://cdn.discordapp.com/emojis/${emoji.id}.${ext}?size=128&quality=lossless`;
}

function stickerUrl(sticker) {
  const ext = sticker.format === 3 ? "json" : sticker.format === 4 ? "gif" : "png";
  return `https://media.discordapp.net/stickers/${sticker.id}.${ext}?size=320`;
}

function sanitizeEmojiName(raw) {
  let s = String(raw || "").replace(/[^A-Za-z0-9_]/g, "_").replace(/_+/g, "_").slice(0, 32);
  if (s.length < 2) s = (s + "_emoji").slice(0, 32);
  return s;
}

function extractExpressions(message) {
  if (!message || typeof message !== "object") return [];
  const out = [];
  const seenEmoji = new Set();
  const seenSticker = new Set();

  if (typeof message.content === "string") {
    const re = /<(a?):([A-Za-z0-9_]{1,64}):(\d{15,22})>/g;
    let m;
    while ((m = re.exec(message.content)) !== null) {
      const id = m[3];
      if (seenEmoji.has(id)) continue;
      seenEmoji.add(id);
      const animated = m[1] === "a";
      const name = m[2];
      out.push({
        kind: "emoji",
        id,
        name,
        animated,
        url: emojiUrl({ id, animated }),
        label: `:${name}: emoji`,
      });
    }
  }

  const stickers = [];
  if (Array.isArray(message.sticker_items)) stickers.push(...message.sticker_items);
  if (Array.isArray(message.stickers)) stickers.push(...message.stickers);
  for (const st of stickers) {
    if (!st || !st.id) continue;
    const id = String(st.id);
    if (seenSticker.has(id)) continue;
    seenSticker.add(id);
    const name = String(st.name || "sticker");
    const format = Number(st.format_type) || 1;
    out.push({
      kind: "sticker",
      id,
      name,
      format,
      url: stickerUrl({ id, format }),
      label: `${name} sticker`,
    });
  }

  return out;
}

function parseEmojiInput(input) {
  const s = String(input || "").trim();
  const mTag = s.match(/^<(a?):([A-Za-z0-9_]{1,64}):(\d{15,22})>$/);
  if (mTag) {
    return {
      kind: "emoji",
      animated: mTag[1] === "a",
      name: mTag[2],
      id: mTag[3],
    };
  }
  const mUrl = s.match(/^https:\/\/(?:cdn\.discordapp\.com|media\.discordapp\.net)\/emojis\/(\d{15,22})\.(gif|png|webp)/i);
  if (mUrl) {
    return {
      kind: "emoji",
      id: mUrl[1],
      animated: mUrl[2].toLowerCase() === "gif",
      name: "emoji_" + mUrl[1].slice(-4),
    };
  }
  return null;
}

/* ---------------- Server Permissions Lookup ---------------- */
function pad20(id) {
  return String(id || "").replace(/\D/g, "").padStart(20, "0");
}

function toBigIntPerm(val) {
  try {
    if (typeof val === "bigint") return val;
    if (typeof val === "number" && Number.isFinite(val)) return BigInt(Math.trunc(val));
    if (typeof val === "string" && val.trim() !== "") return BigInt(val.trim());
  } catch (_) {}
  return 0n;
}

async function getCurrentUserId() {
  try {
    const me = await phoenix.discord.me();
    if (me && me.id) return String(me.id);
    if (typeof me === "string") {
      const parsed = JSON.parse(me);
      if (parsed && parsed.id) return String(parsed.id);
    }
  } catch (_) {}
  try {
    const rows = await phoenix.stores.sql("SELECT CAST(v AS TEXT) AS v FROM meta WHERE k = 'me' LIMIT 1");
    if (Array.isArray(rows) && rows[0]?.v) {
      const parsed = JSON.parse(rows[0].v);
      if (parsed && parsed.id) return String(parsed.id);
    }
  } catch (_) {}
  return null;
}

async function canAddEmojis(guild, guildId, meId) {
  const ownerId = guild?.properties?.owner_id ?? guild?.owner_id;
  if (ownerId && String(ownerId) === String(meId)) return true;

  let roleIds = [];
  try {
    const key = `${pad20(guildId)}:${pad20(meId)}`;
    const rows = await phoenix.stores.sql("SELECT CAST(v AS TEXT) AS v FROM members WHERE k = ? LIMIT 1", key);
    if (Array.isArray(rows) && rows[0]?.v) {
      const member = JSON.parse(rows[0].v);
      if (Array.isArray(member?.roles)) {
        roleIds = member.roles.map((r) => String(r));
      }
    }
  } catch (_) {}

  const roles = Array.isArray(guild?.roles) ? guild.roles : [];
  let perms = 0n;
  for (const role of roles) {
    const rid = String(role?.id || "");
    if (rid === String(guildId) || roleIds.includes(rid)) {
      perms |= toBigIntPerm(role?.permissions);
    }
  }

  return (perms & (PERM_ADMINISTRATOR | PERM_MANAGE_EXPRESSIONS | PERM_CREATE_EXPRESSIONS)) !== 0n;
}

async function getManageableServers() {
  const meId = await getCurrentUserId();
  if (!meId) return [];

  let rows = [];
  try {
    rows = await phoenix.stores.sql("SELECT k, CAST(v AS TEXT) AS v FROM guilds");
  } catch (e) {
    phoenix.log.warn("[expression-manager] sql guilds failed:", e);
    return [];
  }
  if (!Array.isArray(rows)) return [];

  const list = [];
  for (const row of rows) {
    if (!row?.k || !row?.v) continue;
    const rawKey = String(row.k);
    const id = rawKey.split(":").pop().replace(/^0+/, "") || "0";
    let guild;
    try {
      guild = JSON.parse(row.v);
    } catch (_) {
      continue;
    }
    const name = guild?.properties?.name || guild?.name || "";
    if (!name) continue;
    if (await canAddEmojis(guild, id, meId)) {
      list.push({ id, name });
    }
  }

  list.sort((a, b) => a.name.toLowerCase().localeCompare(b.name.toLowerCase()));
  return list;
}

/* ---------------- Emoji Clone Flow ---------------- */
function formatDiscordError(status, bodyText) {
  let code = null;
  try {
    const obj = typeof bodyText === "string" ? JSON.parse(bodyText) : bodyText;
    if (obj && obj.code !== undefined) code = Number(obj.code);
  } catch (_) {}

  if (code === 30008) return "That server has no free emoji slots left";
  if (code === 50045) return "This emoji image is too big for Discord";
  if (code === 50046) return "Discord could not read this emoji image";
  if (status === 403) return "You don't have permission to add emojis there";
  if (status === 429) return "Discord rate limited the request. Try again soon.";
  if (status === 400) return "Discord rejected this emoji";
  return `Failed to add emoji (HTTP ${status})`;
}

async function pickOne(title, items, labelFn) {
  if (items.length === 0) return null;
  if (items.length === 1) return items[0];
  const idx = await phoenix.ui.choose({
    title,
    options: items.map(labelFn),
  });
  if (idx === null || idx === undefined || idx < 0 || !items[idx]) return null;
  return items[idx];
}

async function cloneEmoji(emoji, customName) {
  if (libId === null || !phoenix.native) {
    phoenix.ui.toast("ExpressionManager: native DLL not loaded (required for binary image fetch)");
    return false;
  }

  const name = sanitizeEmojiName(customName || emoji.name);
  const servers = await getManageableServers();
  if (servers.length === 0) {
    phoenix.ui.toast("You can't add emojis in any of your servers");
    return false;
  }

  const server = await pickOne(`Add :${name}: to which server?`, servers, (s) => s.name);
  if (!server) {
    phoenix.ui.toast("Nothing was cloned");
    return false;
  }

  phoenix.ui.toast(`Adding :${name}: to ${server.name}…`);

  const url = emojiUrl(emoji);
  let fetched = "";
  try {
    fetched = phoenix.native.call(libId, "em_fetch_b64", url) || "";
  } catch (e) {
    phoenix.log.warn("[expression-manager] em_fetch_b64 threw:", e);
    phoenix.ui.toast("Failed to fetch emoji image");
    return false;
  }

  if (!fetched.startsWith("OK|")) {
    const err = fetched.startsWith("ERR|") ? fetched.slice(4) : "unknown error";
    phoenix.log.warn("[expression-manager] fetch failed:", err);
    phoenix.ui.toast(`Couldn't download emoji: ${err}`);
    return false;
  }

  const b64 = fetched.slice(3);
  const mime = emoji.animated ? "gif" : "png";
  const imageUri = `data:image/${mime};base64,${b64}`;

  try {
    const res = await phoenix.discord.post(`/guilds/${server.id}/emojis`, {
      name,
      image: imageUri,
    });
    if (res && res.ok) {
      phoenix.ui.toast(`Added :${name}: to ${server.name}!`);
      return true;
    }
    const text = typeof res?.text === "function" ? res.text() : "";
    phoenix.log.warn("[expression-manager] upload failed:", res?.status, text);
    phoenix.ui.toast(formatDiscordError(res?.status ?? 0, text));
  } catch (e) {
    phoenix.log.warn("[expression-manager] upload error:", e);
    phoenix.ui.toast("Discord could not be reached");
  }
  return false;
}

/* ---------------- Message Context Menu ---------------- */
try {
  const rm = phoenix.ui.addMessageAction({
    label: "Emojis & Stickers",
    icon: "Sticker",
    priority: 12,
    visible: (ctx) => extractExpressions(ctx?.message).length > 0,
    children: [
      {
        label: "Clone emoji to a server",
        icon: "Copy",
        async onPress(ctx) {
          const emojis = extractExpressions(ctx?.message).filter((e) => e.kind === "emoji");
          if (emojis.length === 0) {
            phoenix.ui.toast("This message has no custom emoji");
            return;
          }
          const emoji = await pickOne("Which emoji?", emojis, (e) => `:${e.name}:`);
          if (!emoji) return;
          await cloneEmoji(emoji);
        },
      },
      {
        label: "Copy emoji or sticker link",
        icon: "Link",
        async onPress(ctx) {
          const all = extractExpressions(ctx?.message);
          const item = await pickOne("Copy which link?", all, (e) => e.label);
          if (!item) return;
          phoenix.ui.copy(item.url);
          phoenix.ui.toast(`Copied ${item.label} link`);
        },
      },
      {
        label: "Open emoji or sticker in browser",
        icon: "LinkExternalSmall",
        async onPress(ctx) {
          const all = extractExpressions(ctx?.message);
          const item = await pickOne("Open which link?", all, (e) => e.label);
          if (!item) return;
          try {
            phoenix.ui.openUrl(item.url);
          } catch (e) {
            phoenix.ui.toast(String(e));
          }
        },
      },
    ],
  });
  if (typeof rm === "function") cleanups.push(rm);
} catch (e) {
  phoenix.log.error("[expression-manager] addMessageAction failed:", e);
}

/* ---------------- /steal Slash Command ---------------- */
try {
  if (phoenix.commands && typeof phoenix.commands.register === "function") {
    const rm = phoenix.commands.register({
      name: "steal",
      description: "Clone a custom emoji to one of your servers",
      options: [
        { name: "emoji", description: "Custom emoji (<:name:id>) or Discord CDN URL", type: "string", required: true },
        { name: "name", description: "Optional new name (2-32 letters/numbers/_)", type: "string", required: false },
      ],
      async execute(ctx) {
        const parsed = parseEmojiInput(ctx?.options?.emoji);
        if (!parsed) {
          ctx?.reply?.("Pass a custom emoji (<:name:id> or <a:name:id>) or a cdn.discordapp.com/emojis/... URL.");
          return;
        }
        await cloneEmoji(parsed, ctx?.options?.name);
      },
    });
    if (typeof rm === "function") cleanups.push(rm);
  }
} catch (e) {
  phoenix.log.warn("[expression-manager] /steal register failed:", e);
}

phoenix.onUnload(() => {
  while (cleanups.length) {
    try { cleanups.pop()(); } catch (_) {}
  }
  libId = null;
});

(async () => {
  if (!phoenix.native) {
    phoenix.log.info("[expression-manager] waiting for native permission acceptance...");
    return;
  }
  try {
    libId = await phoenix.native.load(NATIVE_URL, NATIVE_SHA256);
    phoenix.log.info("[expression-manager] v1.0.0 ready");
  } catch (e) {
    phoenix.log.error("[expression-manager] init failed:", e);
  }
})();
