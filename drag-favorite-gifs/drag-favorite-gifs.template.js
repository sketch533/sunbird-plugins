// @description Drag and drop favorite GIFs directly in the GIF picker to reorder them
// @version 2.0.1
// @author Shamil
// @platform windows-x86_64
// @permissions gateway discord native

const NATIVE_SHA256 = "__SHA256__";
const NATIVE_URL = "__NATIVE_URL__";

let libId = null;
let alive = true;
let favState = { entries: [], extraSubfields: [], loaded: false };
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
    title: "Enable Drag & Drop for Favorite GIFs",
    description: "Hold and drag any favorite GIF in the GIF picker to reorder it",
    default: true,
    onChange: () => pushConfig(),
  },
  dragThresholdPx: {
    type: "number",
    title: "Drag Threshold in px (3-20)",
    description: "Distance cursor must move while holding LMB before dragging begins (shorter clicks send the GIF)",
    default: 6,
    onChange: () => pushConfig(),
  },
  showStatus: {
    type: "button",
    title: "Check hook status",
    onPress: () => {
      if (libId === null || !phoenix.native) {
        phoenix.ui.toast("DragFavoriteGifs: native DLL not loaded");
        return;
      }
      const st = phoenix.native.call(libId, "dfg_status", "") || "(empty)";
      const full = `${st} | proto=${favState.entries.length} jsMoves=${jsMoves} http=${lastHttpStatus}`;
      phoenix.log.info("[drag-favorite-gifs]", full);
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
  for (let i = 0; i < n; i++) {
    out[i] = parseInt(s.substr(i * 2, 2), 16) || 0;
  }
  return out;
}

function utf8Decode(bytes) {
  let out = "";
  let i = 0;
  while (i < bytes.length) {
    const b0 = bytes[i++];
    if (b0 < 0x80) {
      out += String.fromCharCode(b0);
    } else if ((b0 & 0xe0) === 0xc0 && i < bytes.length) {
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
    if (cp < 0x80) {
      out.push(cp);
    } else if (cp < 0x800) {
      out.push(0xc0 | (cp >> 6), 0x80 | (cp & 0x3f));
    } else if (cp >= 0xd800 && cp <= 0xdbff && i + 1 < str.length) {
      const lo = str.charCodeAt(++i);
      cp = 0x10000 + (((cp & 0x3ff) << 10) | (lo & 0x3ff));
      out.push(0xf0 | (cp >> 18), 0x80 | ((cp >> 12) & 0x3f), 0x80 | ((cp >> 6) & 0x3f), 0x80 | (cp & 0x3f));
    } else {
      out.push(0xe0 | (cp >> 12), 0x80 | ((cp >> 6) & 0x3f), 0x80 | (cp & 0x3f));
    }
  }
  return new Uint8Array(out);
}

/* ---------------- Lossless Protobuf Codec (FrecencyUserSettings) ---------------- */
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
      const [v, p2] = readVarint(buf, pos);
      pos = p2;
      fields.push({ fn, wt, val: v, raw: buf.subarray(start, pos) });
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

function extractFavoriteGifs(frecencyBytes) {
  const top = parsePbFields(frecencyBytes);
  const favField = top.find((f) => f.fn === 2 && f.wt === 2);
  if (!favField) return null;

  const sub = parsePbFields(favField.val);
  const entries = [];
  const extraSubfields = [];

  for (const sf of sub) {
    if (sf.fn === 1 && sf.wt === 2) {
      const entFields = parsePbFields(sf.val);
      let keyStr = "";
      let valueBytes = null;
      for (const ef of entFields) {
        if (ef.fn === 1 && ef.wt === 2) keyStr = utf8Decode(ef.val);
        else if (ef.fn === 2 && ef.wt === 2) valueBytes = ef.val;
      }
      if (keyStr && valueBytes) {
        let order = 0;
        let srcStr = "";
        for (const vf of parsePbFields(valueBytes)) {
          if (vf.fn === 5 && vf.wt === 0) order = Number(vf.val);
          else if (vf.fn === 2 && vf.wt === 2) srcStr = utf8Decode(vf.val);
        }
        entries.push({ key: keyStr, src: srcStr, valueBytes: new Uint8Array(valueBytes), order });
      }
    } else {
      extraSubfields.push(new Uint8Array(sf.raw));
    }
  }
  return { entries, extraSubfields };
}

function rewriteFavoriteGifOrder(valueBytes, newOrder) {
  const fields = parsePbFields(valueBytes);
  const out = [];
  for (const f of fields) {
    if (f.fn === 5) continue;
    for (let i = 0; i < f.raw.length; i++) out.push(f.raw[i]);
  }
  writeVarint(out, (5n << 3n) | 0n);
  writeVarint(out, newOrder);
  return new Uint8Array(out);
}

function encodePartialFavoriteGifs(entries, extraSubfields) {
  const favMsg = [];
  for (const ent of entries) {
    const kBytes = utf8Encode(ent.key);
    const vBytes = rewriteFavoriteGifOrder(ent.valueBytes, ent.order);
    const mapEnt = [];
    writeVarint(mapEnt, (1n << 3n) | 2n);
    writeVarint(mapEnt, kBytes.length);
    for (let i = 0; i < kBytes.length; i++) mapEnt.push(kBytes[i]);
    writeVarint(mapEnt, (2n << 3n) | 2n);
    writeVarint(mapEnt, vBytes.length);
    for (let i = 0; i < vBytes.length; i++) mapEnt.push(vBytes[i]);

    writeVarint(favMsg, (1n << 3n) | 2n);
    writeVarint(favMsg, mapEnt.length);
    for (let i = 0; i < mapEnt.length; i++) favMsg.push(mapEnt[i]);
  }
  for (const raw of extraSubfields) {
    for (let i = 0; i < raw.length; i++) favMsg.push(raw[i]);
  }

  const root = [];
  writeVarint(root, (2n << 3n) | 2n);
  writeVarint(root, favMsg.length);
  for (let i = 0; i < favMsg.length; i++) root.push(favMsg[i]);
  return bytesToBase64(new Uint8Array(root));
}

/* ---------------- Native + Discord Sync ---------------- */
function pushConfig() {
  if (libId === null || !phoenix.native) return;
  const en = settings.enabled ? 1 : 0;
  const thr = clampNum(settings.dragThresholdPx, 3, 20, 6);
  try { phoenix.native.call(libId, "dfg_set_config", `${en},${thr}`); } catch (_) {}
}

function pushFavsToNative() {
  if (libId === null || !phoenix.native) return;
  const urls = [];
  for (const e of favState.entries) {
    if (e.key) urls.push(e.key);
    if (e.src && e.src !== e.key) urls.push(e.src);
  }
  try { phoenix.native.call(libId, "dfg_set_favs", urls.join("\n")); } catch (_) {}
}

function ingestFrecencyBytes(bytes, sourceName) {
  if (!bytes || bytes.length === 0) return false;
  const parsed = extractFavoriteGifs(bytes);
  if (!parsed) return false;
  favState = {
    entries: parsed.entries,
    extraSubfields: parsed.extraSubfields,
    loaded: true,
  };
  pushFavsToNative();
  phoenix.log.info("[drag-favorite-gifs] loaded", favState.entries.length, "favorite GIFs from", sourceName);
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
    phoenix.log.warn("[drag-favorite-gifs] sqlite read failed:", e);
  }
  return false;
}

async function applyMove(srcUrl, dstUrl, insertAfter) {
  if (!srcUrl || !dstUrl || srcUrl === dstUrl) return;
  if (!favState.loaded || favState.entries.length === 0) {
    await loadFromSqlite();
  }
  if (!favState.loaded || favState.entries.length === 0) {
    phoenix.ui.toast("DragFavoriteGifs: favorite GIFs proto not loaded yet");
    return;
  }

  const ordered = [...favState.entries].sort((a, b) => b.order - a.order);
  const srcIdx = ordered.findIndex((e) => e.key === srcUrl || e.src === srcUrl);
  const dstIdxOrig = ordered.findIndex((e) => e.key === dstUrl || e.src === dstUrl);
  if (srcIdx < 0 || dstIdxOrig < 0) {
    phoenix.log.warn("[drag-favorite-gifs] URL not found in proto:", srcUrl, dstUrl);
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

  const n = ordered.length;
  const updated = ordered.map((e, i) => ({
    key: e.key,
    src: e.src,
    valueBytes: e.valueBytes,
    order: (n - i) * 10,
  }));

  if (patchInFlight) return;
  patchInFlight = true;
  try {
    const b64 = encodePartialFavoriteGifs(updated, favState.extraSubfields);
    const res = await phoenix.discord.patch("/users/@me/settings-proto/2", { settings: b64 });
    lastHttpStatus = String(res.status);
    if (!res.ok) {
      let msg = "";
      try { msg = await res.text(); } catch (_) {}
      phoenix.log.error("[drag-favorite-gifs] PATCH failed", res.status, msg);
      phoenix.ui.toast(`DragFavoriteGifs: save failed (HTTP ${res.status})`);
    } else {
      favState.entries = updated;
      jsMoves++;
      pushFavsToNative();
      phoenix.log.info("[drag-favorite-gifs] reordered:", srcUrl, "->", targetIdx);
    }
  } catch (e) {
    lastHttpStatus = "err";
    phoenix.log.error("[drag-favorite-gifs] PATCH error:", e);
    phoenix.ui.toast("DragFavoriteGifs: failed to save order");
  } finally {
    patchInFlight = false;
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
    phoenix.log.info("[drag-favorite-gifs] waiting for native permission acceptance...");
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
        const mv = phoenix.native.call(libId, "dfg_poll_move", "");
        if (mv && mv.length > 0) {
          const parts = mv.split("\t");
          if (parts.length >= 3) {
            await applyMove(parts[0], parts[1], Number(parts[2]) !== 0);
          }
        }
      } catch (_) {}
    }
  } catch (e) {
    phoenix.log.error("[drag-favorite-gifs] init failed:", e);
  }
})();
