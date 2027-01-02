// @description Drag and drop favorite emojis directly in the Emoji Picker to reorder them (like Vencord DragFavoriteEmotes), plus interactive /fav-emotes reorder menu
// @version 1.0.0
// @author Shamil
// @platform windows-x86_64
// @permissions gateway discord native

const NATIVE_SHA256 = "__SHA256__";
const NATIVE_URL = "__NATIVE_URL__";

let libId = null;
let alive = true;
let favState = { emojis: [], extraSubfields: [], loaded: false };
let jsMoves = 0;
let lastHttpStatus = "-";
let patchInFlight = false;
const unsubs = [];

function clampNum(v, lo, hi, fallback) {
  const n = Number(v);
  if (!Number.isFinite(n)) return fallback;
  return Math.max(lo, Math.min(hi, Math.round(n)));
}

const settings = phoenix.settings.define({
  enabled: {
    type: "switch",
    title: "Enable Drag & Drop for Favorite Emojis",
    description: "Hold and drag any favorite emoji in the Emoji Picker to reorder it",
    default: true,
    onChange: () => pushConfig(),
  },
  dragThresholdPx: {
    type: "number",
    title: "Drag Threshold in px (3-20)",
    description: "Distance cursor must move while holding LMB before dragging begins (shorter clicks insert the emoji)",
    default: 6,
    onChange: () => pushConfig(),
  },
  favoritesSection: {
    type: "select",
    title: "Favorites Grid Section",
    description: "Which emoji grid section maps to Favorite Emojis (use auto unless your picker shows another section above Favorites)",
    options: ["auto", "first", "second"],
    default: "auto",
    onChange: () => pushConfig(),
  },
  openReorder: {
    type: "button",
    title: "Reorder Favorite Emojis...",
    onPress: () => {
      openReorderPage().catch((e) => phoenix.ui.toast(`Failed: ${e?.message ?? e}`));
    },
  },
  showStatus: {
    type: "button",
    title: "Check hook status",
    onPress: () => {
      if (libId === null || !phoenix.native) {
        phoenix.ui.toast("DragFavoriteEmotes: native DLL not loaded");
        return;
      }
      const st = phoenix.native.call(libId, "dfe_status", "") || "(empty)";
      const full = `${st} | proto=${favState.emojis.length} jsMoves=${jsMoves} http=${lastHttpStatus}`;
      phoenix.log.info("[drag-favorite-emotes]", full);
      phoenix.ui.toast(full);
    },
  },
});

/* ---------------- Pure-JS Base64, Hex & UTF-8 helpers ---------------- */
const B64_ALPHA = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

function bytesToBase64(bytes) {
  let out = "";
  for (let i = 0; i < bytes.length; i += 3) {
    const b0 = bytes[i];
    const b1 = i + 1 < bytes.length ? bytes[i + 1] : 0;
    const b2 = i + 2 < bytes.length ? bytes[i + 2] : 0;
    const trip = (b0 << 16) | (b1 << 8) | b2;
    out += B64_ALPHA[(trip >> 18) & 63];
    out += B64_ALPHA[(trip >> 12) & 63];
    out += i + 1 < bytes.length ? B64_ALPHA[(trip >> 6) & 63] : "=";
    out += i + 2 < bytes.length ? B64_ALPHA[trip & 63] : "=";
  }
  return out;
}

function base64ToBytes(str) {
  const clean = String(str || "").replace(/[\s=]+/g, "");
  const out = [];
  for (let i = 0; i < clean.length; i += 4) {
    const c0 = B64_ALPHA.indexOf(clean[i]);
    const c1 = B64_ALPHA.indexOf(clean[i + 1]);
    const c2 = i + 2 < clean.length ? B64_ALPHA.indexOf(clean[i + 2]) : -1;
    const c3 = i + 3 < clean.length ? B64_ALPHA.indexOf(clean[i + 3]) : -1;
    if (c0 < 0 || c1 < 0) break;
    out.push((c0 << 2) | (c1 >> 4));
    if (c2 >= 0) out.push(((c1 & 15) << 4) | (c2 >> 2));
    if (c3 >= 0) out.push(((c2 & 3) << 6) | c3);
  }
  return new Uint8Array(out);
}

function hexToBytes(hex) {
  const s = String(hex || "").trim();
  const n = s.length >> 1;
  const out = new Uint8Array(n);
  for (let i = 0; i < n; i++) out[i] = parseInt(s.substr(i * 2, 2), 16) || 0;
  return out;
}

function utf8Decode(bytes) {
  let out = "";
  let i = 0;
  while (i < bytes.length) {
    const b0 = bytes[i++];
    if (b0 < 0x80) out += String.fromCharCode(b0);
    else if ((b0 & 0xe0) === 0xc0 && i < bytes.length) {
      const b1 = bytes[i++];
      out += String.fromCharCode(((b0 & 0x1f) << 6) | (b1 & 0x3f));
    } else if ((b0 & 0xf0) === 0xe0 && i + 1 < bytes.length) {
      const b1 = bytes[i++], b2 = bytes[i++];
      out += String.fromCharCode(((b0 & 0x0f) << 12) | ((b1 & 0x3f) << 6) | (b2 & 0x3f));
    } else if ((b0 & 0xf8) === 0xf0 && i + 2 < bytes.length) {
      const b1 = bytes[i++], b2 = bytes[i++], b3 = bytes[i++];
      const cp = (((b0 & 0x07) << 18) | ((b1 & 0x3f) << 12) | ((b2 & 0x3f) << 6) | (b3 & 0x3f)) - 0x10000;
      out += String.fromCharCode(0xd800 + (cp >> 10), 0xdc00 + (cp & 0x3ff));
    }
  }
  return out;
}

function utf8Encode(str) {
  const out = [];
  for (let i = 0; i < str.length; i++) {
    let cp = str.charCodeAt(i);
    if (cp < 0x80) out.push(cp);
    else if (cp < 0x800) out.push(0xc0 | (cp >> 6), 0x80 | (cp & 0x3f));
    else if (cp >= 0xd800 && cp <= 0xdbff && i + 1 < str.length) {
      const lo = str.charCodeAt(++i);
      cp = 0x10000 + (((cp & 0x3ff) << 10) | (lo & 0x3ff));
      out.push(0xf0 | (cp >> 18), 0x80 | ((cp >> 12) & 0x3f), 0x80 | ((cp >> 6) & 0x3f), 0x80 | (cp & 0x3f));
    } else {
      out.push(0xe0 | (cp >> 12), 0x80 | ((cp >> 6) & 0x3f), 0x80 | (cp & 0x3f));
    }
  }
  return new Uint8Array(out);
}

/* ---------------- Lossless Protobuf Codec (FrecencyUserSettings field 5: FavoriteEmojis) ---------------- */
function readVarint(buf, pos) {
  let val = 0n;
  let shift = 0n;
  while (pos < buf.length) {
    const b = buf[pos++];
    val |= BigInt(b & 0x7f) << shift;
    if ((b & 0x80) === 0) break;
    shift += 7n;
  }
  return [val, pos];
}

function writeVarint(arr, valBig) {
  let v = typeof valBig === "bigint" ? valBig : BigInt(Math.max(0, Math.floor(valBig)));
  while (v >= 0x80n) {
    arr.push(Number(v & 0x7fn) | 0x80);
    v >>= 7n;
  }
  arr.push(Number(v));
}

function parsePbFields(buf) {
  const fields = [];
  let pos = 0;
  while (pos < buf.length) {
    const start = pos;
    const [tag, p1] = readVarint(buf, pos);
    pos = p1;
    const fn = Number(tag >> 3n);
    const wt = Number(tag & 7n);
    if (fn <= 0) break;
    if (wt === 0) {
      const [, p2] = readVarint(buf, pos);
      pos = p2;
      fields.push({ fn, wt, val: null, raw: buf.subarray(start, pos) });
    } else if (wt === 1) {
      if (pos + 8 > buf.length) break;
      pos += 8;
      fields.push({ fn, wt, val: buf.subarray(pos - 8, pos), raw: buf.subarray(start, pos) });
    } else if (wt === 2) {
      const [lnBig, p2] = readVarint(buf, pos);
      const ln = Number(lnBig);
      if (ln < 0 || p2 + ln > buf.length) break;
      const v = buf.subarray(p2, p2 + ln);
      pos = p2 + ln;
      fields.push({ fn, wt, val: v, raw: buf.subarray(start, pos) });
    } else if (wt === 5) {
      if (pos + 4 > buf.length) break;
      pos += 4;
      fields.push({ fn, wt, val: buf.subarray(pos - 4, pos), raw: buf.subarray(start, pos) });
    } else {
      break;
    }
  }
  return fields;
}

function extractFavoriteEmojis(frecencyBytes) {
  const top = parsePbFields(frecencyBytes);
  const favField = top.find((f) => f.fn === 5 && f.wt === 2);
  if (!favField) return null;
  const sub = parsePbFields(favField.val);
  const emojis = [];
  const extraSubfields = [];
  for (const sf of sub) {
    if (sf.fn === 1 && sf.wt === 2) emojis.push(utf8Decode(sf.val));
    else extraSubfields.push(new Uint8Array(sf.raw));
  }
  return { emojis, extraSubfields };
}

function encodePartialFavoriteEmojis(emojis, extraSubfields) {
  const favMsg = [];
  for (const e of emojis) {
    const eb = utf8Encode(String(e));
    writeVarint(favMsg, (1n << 3n) | 2n);
    writeVarint(favMsg, eb.length);
    for (let i = 0; i < eb.length; i++) favMsg.push(eb[i]);
  }
  for (const raw of extraSubfields) {
    for (let i = 0; i < raw.length; i++) favMsg.push(raw[i]);
  }
  const root = [];
  writeVarint(root, (5n << 3n) | 2n);
  writeVarint(root, favMsg.length);
  for (let i = 0; i < favMsg.length; i++) root.push(favMsg[i]);
  return bytesToBase64(new Uint8Array(root));
}

/* ---------------- Native + Discord Sync ---------------- */
function secModeNum() {
  if (settings.favoritesSection === "first") return 1;
  if (settings.favoritesSection === "second") return 2;
  return 0;
}

function pushConfig() {
  if (libId === null || !phoenix.native) return;
  const en = settings.enabled ? 1 : 0;
  const thr = clampNum(settings.dragThresholdPx, 3, 20, 6);
  const sec = secModeNum();
  try { phoenix.native.call(libId, "dfe_set_config", `${en},${thr},${sec}`); } catch (_) {}
}

function pushFavsToNative() {
  if (libId === null || !phoenix.native) return;
  try { phoenix.native.call(libId, "dfe_set_favs", favState.emojis.join("\n")); } catch (_) {}
}

function ingestFrecencyBytes(bytes, sourceName) {
  if (!bytes || bytes.length === 0) return false;
  const parsed = extractFavoriteEmojis(bytes);
  if (!parsed) return false;
  favState = { emojis: parsed.emojis, extraSubfields: parsed.extraSubfields, loaded: true };
  pushFavsToNative();
  phoenix.log.info("[drag-favorite-emotes] loaded", favState.emojis.length, "favorite emojis from", sourceName);
  return true;
}

async function loadFromSqlite() {
  if (!phoenix.stores || typeof phoenix.stores.sql !== "function") return false;
  try {
    const rows = await phoenix.stores.sql(
      "SELECT hex(v) AS h FROM user_settings_proto WHERE k = 'settings.frecency' LIMIT 1"
    );
    if (Array.isArray(rows) && rows.length > 0 && rows[0]?.h) {
      return ingestFrecencyBytes(hexToBytes(rows[0].h), "cache.sqlite");
    }
  } catch (e) {
    phoenix.log.warn("[drag-favorite-emotes] sqlite read failed:", e);
  }
  return false;
}

async function saveEmojiOrder(nextList) {
  if (patchInFlight) return false;
  patchInFlight = true;
  try {
    const b64 = encodePartialFavoriteEmojis(nextList, favState.extraSubfields);
    const res = await phoenix.discord.patch("/users/@me/settings-proto/2", { settings: b64 });
    lastHttpStatus = String(res.status);
    if (!res.ok) {
      let msg = "";
      try { msg = await res.text(); } catch (_) {}
      phoenix.log.error("[drag-favorite-emotes] PATCH failed", res.status, msg);
      phoenix.ui.toast(`DragFavoriteEmotes: save failed (HTTP ${res.status})`);
      return false;
    }
    favState.emojis = [...nextList];
    jsMoves++;
    pushFavsToNative();
    return true;
  } catch (e) {
    lastHttpStatus = "err";
    phoenix.log.error("[drag-favorite-emotes] PATCH error:", e);
    phoenix.ui.toast("DragFavoriteEmotes: failed to save order");
    return false;
  } finally {
    patchInFlight = false;
  }
}

async function applyMove(srcIdxHint, dstIdxHint, insertAfter, srcKey, dstKey) {
  if (!favState.loaded || favState.emojis.length === 0) await loadFromSqlite();
  if (!favState.loaded || favState.emojis.length === 0) {
    phoenix.ui.toast("DragFavoriteEmotes: favorite emojis not loaded yet");
    return;
  }
  const ordered = [...favState.emojis];
  let srcIdx = ordered.indexOf(srcKey);
  if (srcIdx < 0) srcIdx = srcIdxHint;
  let dstIdxOrig = ordered.indexOf(dstKey);
  if (dstIdxOrig < 0) dstIdxOrig = dstIdxHint;
  if (srcIdx < 0 || dstIdxOrig < 0 || srcIdx >= ordered.length || dstIdxOrig >= ordered.length || srcIdx === dstIdxOrig) {
    return;
  }

  const [moved] = ordered.splice(srcIdx, 1);
  let targetIdx = dstIdxOrig;
  if (srcIdx < dstIdxOrig) targetIdx -= 1;
  if (insertAfter) targetIdx += 1;
  if (targetIdx === srcIdx && srcIdx !== dstIdxOrig) targetIdx = dstIdxOrig;
  if (targetIdx < 0) targetIdx = 0;
  if (targetIdx > ordered.length) targetIdx = ordered.length;
  ordered.splice(targetIdx, 0, moved);

  if (await saveEmojiOrder(ordered)) {
    phoenix.log.info("[drag-favorite-emotes] reordered:", moved, "->", targetIdx);
  }
}

/* ---------------- Interactive Reorder Page (/fav-emotes) ---------------- */
function formatEmojiLabel(token, idx) {
  const isCustom = /^\d{15,22}$/.test(token);
  return isCustom ? `${idx + 1}. Custom #${token}` : `${idx + 1}. :${token}:`;
}

async function openReorderPage() {
  if (!favState.loaded || favState.emojis.length === 0) await loadFromSqlite();
  if (favState.emojis.length === 0) {
    phoenix.ui.toast("No favorite emojis found in settings");
    return;
  }
  let draft = [...favState.emojis];
  let selectedIdx = 0;
  let dirty = false;

  const page = phoenix.ui.openPage({ title: "Favorite Emojis Order", sections: [] });

  function render() {
    if (selectedIdx >= draft.length) selectedIdx = Math.max(0, draft.length - 1);
    const sel = draft[selectedIdx];
    const isCustom = /^\d{15,22}$/.test(sel);
    page.update?.({
      title: dirty ? "Favorite Emojis Order (unsaved)" : "Favorite Emojis Order",
      sections: [
        {
          type: "text",
          title: `${draft.length} favorite emoji(s)`,
          text: "Use the buttons below to move the selected emoji, then click Save Order.",
        },
        {
          type: "panes",
          width: 240,
          height: 320,
          items: draft.map((tok, i) => ({
            label: formatEmojiLabel(tok, i),
            selected: i === selectedIdx,
            onPress() { selectedIdx = i; render(); },
          })),
          lines: [
            { text: isCustom ? `Custom emoji ID: ${sel}` : `:${sel}:`, style: "heading" },
            { text: `Position: ${selectedIdx + 1} of ${draft.length}`, style: "body" },
            { text: dirty ? "Unsaved changes" : "Synced with Discord", style: "muted", dot: dirty ? 0xF0B232 : 0x57F287 },
          ],
        },
        {
          type: "buttons",
          buttons: [
            {
              label: "Top",
              onPress() {
                if (selectedIdx <= 0) return;
                const [m] = draft.splice(selectedIdx, 1);
                draft.unshift(m);
                selectedIdx = 0;
                dirty = true;
                render();
              },
            },
            {
              label: "Up",
              onPress() {
                if (selectedIdx <= 0) return;
                const tmp = draft[selectedIdx - 1];
                draft[selectedIdx - 1] = draft[selectedIdx];
                draft[selectedIdx] = tmp;
                selectedIdx--;
                dirty = true;
                render();
              },
            },
            {
              label: "Down",
              onPress() {
                if (selectedIdx >= draft.length - 1) return;
                const tmp = draft[selectedIdx + 1];
                draft[selectedIdx + 1] = draft[selectedIdx];
                draft[selectedIdx] = tmp;
                selectedIdx++;
                dirty = true;
                render();
              },
            },
            {
              label: "Bottom",
              onPress() {
                if (selectedIdx >= draft.length - 1) return;
                const [m] = draft.splice(selectedIdx, 1);
                draft.push(m);
                selectedIdx = draft.length - 1;
                dirty = true;
                render();
              },
            },
            {
              label: "Save Order",
              primary: true,
              onPress() {
                saveEmojiOrder(draft).then((ok) => {
                  if (ok) {
                    dirty = false;
                    phoenix.ui.toast("Favorite emoji order saved");
                    render();
                  }
                });
              },
            },
          ],
        },
      ],
    });
  }

  render();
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

onGw(["userSettingsProtoUpdate", "USER_SETTINGS_PROTO_UPDATE"], (d) => {
  const st = d?.settings;
  if (st && Number(st.type) === 2 && typeof st.proto === "string" && st.proto.length > 0) {
    ingestFrecencyBytes(base64ToBytes(st.proto), "USER_SETTINGS_PROTO_UPDATE");
  }
});

onGw(["ready", "READY"], (d) => {
  const p = d?.user_settings_proto;
  if (typeof p === "string" && p.length > 0) {
    if (ingestFrecencyBytes(base64ToBytes(p), "READY")) return;
  }
  loadFromSqlite();
});

if (typeof phoenix.commands?.register === "function") {
  unsubs.push(phoenix.commands.register({
    name: "fav-emotes",
    description: "Open interactive reorder dialog for your favorite emojis",
    execute() {
      openReorderPage().catch((e) => phoenix.ui.toast(`Failed: ${e?.message ?? e}`));
    },
  }));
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
    phoenix.log.info("[drag-favorite-emotes] waiting for native permission acceptance...");
    await loadFromSqlite();
    return;
  }
  try {
    libId = await phoenix.native.load(NATIVE_URL, NATIVE_SHA256);
    pushConfig();
    await loadFromSqlite();

    while (alive) {
      await phoenix.sleep(100);
      if (!alive || libId === null || !phoenix.native) break;
      try {
        const mv = phoenix.native.call(libId, "dfe_poll_move", "");
        if (mv && mv.length > 0) {
          const parts = mv.split("\t");
          if (parts.length >= 5) {
            await applyMove(Number(parts[0]), Number(parts[1]), Number(parts[2]) !== 0, parts[3], parts[4]);
          }
        }
      } catch (_) {}
    }
  } catch (e) {
    phoenix.log.error("[drag-favorite-emotes] init failed:", e);
  }
})();
