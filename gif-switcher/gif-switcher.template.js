// @description Switch GIF picker between Tenor (v2), Giphy, and Klipy (Discord) with inline picker bar
// @version 1.0.10
// @author Shamil
// @platform windows-x86_64
// @permissions discord-write http native

const NATIVE_SHA256 = "__SHA256__";
const NATIVE_URL = "__NATIVE_URL__";

const PROVIDERS = ["tenor", "giphy", "klipy"];
const PROVIDER_LABELS = { tenor: "Tenor", giphy: "Giphy", klipy: "Klipy" };
const GIPHY_KEY = "Gc7131jiJuvI7IdN0HZ1D7nh0ow5BU6g";

let tenorCfg = {
  url: "https://tenor.googleapis.com/v2",
  key: "",
  clientKey: "tenor_web",
};
let tenorKeyPromise = null;

let libId = null;
let pollTimer = null;
let activeProvider = "tenor";
const frontCache = {};
const FRONT_CACHE_TTL_MS = 5 * 60 * 1000;
let stats = { search: 0, trending: 0, suggest: 0, errors: 0 };
const cleanups = [];

const settings = phoenix.settings.define({
  provider: {
    type: "select",
    title: "GIF provider",
    description: "Choose where the GIF picker searches (Tenor v2, Giphy, or Discord's built-in Klipy)",
    options: [
      { value: "tenor", label: "Tenor" },
      { value: "giphy", label: "Giphy" },
      { value: "klipy", label: "Klipy (Discord)" },
    ],
    default: "tenor",
    onChange: (val) => {
      activeProvider = normalizeProvider(val);
      pushNativeConfig();
    },
  },
  showBar: {
    type: "switch",
    title: "Show inline switcher bar",
    description: "Display clickable Tenor | Giphy | Klipy pills right next to the GIF search bar",
    default: true,
    onChange: () => pushNativeConfig(),
  },
  showStatus: {
    type: "button",
    title: "Check status",
    onPress: () => {
      const msg = getStatusText();
      phoenix.log.info("[gif-switcher]", msg);
      phoenix.ui.toast(msg);
    },
  },
});

function normalizeProvider(v) {
  const s = String(v || "").toLowerCase();
  if (s === "giphy") return "giphy";
  if (s === "klipy") return "klipy";
  return "tenor";
}

function providerIndex(v) {
  const idx = PROVIDERS.indexOf(normalizeProvider(v));
  return idx >= 0 ? idx : 0;
}

function pushNativeConfig() {
  if (libId === null || !phoenix.native) return;
  const show = settings.showBar ? 1 : 0;
  const pidx = providerIndex(activeProvider);
  try {
    phoenix.native.call(libId, "gs_set_config", `${show},${pidx}`);
  } catch (_) {}
}

function setProvider(next, notify) {
  const p = normalizeProvider(next);
  activeProvider = p;
  try { settings.provider = p; } catch (_) {}
  try { if (phoenix.storage && typeof phoenix.storage.set === "function") phoenix.storage.set("provider", p); } catch (_) {}
  pushNativeConfig();
  if (notify && phoenix.ui && typeof phoenix.ui.toast === "function") {
    phoenix.ui.toast(`GIF provider: ${PROVIDER_LABELS[p]}`);
  }
}

function getStatusText() {
  const nst = (libId !== null && phoenix.native)
    ? (phoenix.native.call(libId, "gs_status", "") || "(empty)")
    : "native=not loaded";
  return `prov=${PROVIDER_LABELS[activeProvider]} | req=s:${stats.search}/t:${stats.trending}/sg:${stats.suggest}/e:${stats.errors} | ${nst}`;
}

/* Pure-JS base64 decoder (works even if QuickJS lacks atob) */
function b64DecodeUtf8(input) {
  if (typeof atob === "function") {
    try { return atob(input); } catch (_) {}
  }
  const chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  const clean = String(input || "").replace(/[^A-Za-z0-9+/=]/g, "");
  let out = "";
  let i = 0;
  while (i < clean.length) {
    const e1 = chars.indexOf(clean[i++]);
    const e2 = chars.indexOf(clean[i++]);
    const e3 = chars.indexOf(clean[i++]);
    const e4 = chars.indexOf(clean[i++]);
    if (e1 < 0 || e2 < 0) break;
    const c1 = (e1 << 2) | (e2 >> 4);
    out += String.fromCharCode(c1);
    if (e3 >= 0) {
      const c2 = ((e2 & 15) << 4) | (e3 >> 2);
      out += String.fromCharCode(c2);
      if (e4 >= 0) {
        const c3 = ((e3 & 3) << 6) | e4;
        out += String.fromCharCode(c3);
      }
    }
  }
  return out;
}

function parsePathAndQuery(rawPath) {
  const s = String(rawPath || "");
  const qIdx = s.indexOf("?");
  const pathname = qIdx >= 0 ? s.slice(0, qIdx) : s;
  const query = {};
  if (qIdx >= 0) {
    const qs = s.slice(qIdx + 1).split("#")[0];
    for (const part of qs.split("&")) {
      if (!part) continue;
      const eq = part.indexOf("=");
      const k = eq >= 0 ? part.slice(0, eq) : part;
      const v = eq >= 0 ? part.slice(eq + 1) : "";
      try {
        query[decodeURIComponent(k.replace(/\+/g, " "))] = decodeURIComponent(v.replace(/\+/g, " "));
      } catch (_) {
        query[k] = v;
      }
    }
  }
  return { pathname, query };
}

async function httpGetJson(url) {
  const res = await phoenix.fetch(url, {
    method: "GET",
    headers: { "User-Agent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64)" },
  });
  const text = typeof res.text === "function" ? await res.text() : String(res.body || "");
  let json = null;
  try { json = JSON.parse(text); } catch (_) {}
  return { status: Number(res.status || 0), json, text };
}

async function refreshTenorKey() {
  if (tenorKeyPromise) return tenorKeyPromise;
  tenorKeyPromise = (async () => {
    try {
      const res = await phoenix.fetch("https://tenor.com/", {
        method: "GET",
        headers: { "User-Agent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64)" },
      });
      const html = typeof res.text === "function" ? await res.text() : String(res.body || "");
      const m = html.match(/<script\s+id="data"[^>]*>([^<]+)<\/script>/i);
      if (!m) return false;
      const cfg = JSON.parse(b64DecodeUtf8(m[1]));
      if (cfg && cfg.API_V2_KEY && cfg.API_V2_URL) {
        tenorCfg = {
          url: String(cfg.API_V2_URL).replace(/\/+$/, ""),
          key: String(cfg.API_V2_KEY),
          clientKey: String(cfg.API_V2_CLIENT_KEY || "tenor_web"),
        };
        phoenix.log.info("[gif-switcher] loaded Tenor v2 web key");
        return true;
      }
    } catch (e) {
      phoenix.log.warn("[gif-switcher] Tenor key refresh failed:", e);
    }
    return false;
  })();
  try {
    return await tenorKeyPromise;
  } finally {
    tenorKeyPromise = null;
  }
}

async function tenorFetch(endpoint, params) {
  if (!tenorCfg.key) {
    const ok = await refreshTenorKey();
    if (!ok || !tenorCfg.key) {
      throw new Error("Tenor key unavailable");
    }
  }
  const buildUrl = () => {
    const qs = [`key=${encodeURIComponent(tenorCfg.key)}`, `client_key=${encodeURIComponent(tenorCfg.clientKey)}`];
    for (const [k, v] of Object.entries(params || {})) {
      if (v !== undefined && v !== null && v !== "") {
        qs.push(`${encodeURIComponent(k)}=${encodeURIComponent(String(v))}`);
      }
    }
    return `${tenorCfg.url}${endpoint}?${qs.join("&")}`;
  };
  let r = await httpGetJson(buildUrl());
  if ((r.status === 400 || r.status === 403) && await refreshTenorKey()) {
    r = await httpGetJson(buildUrl());
  }
  if (r.status < 200 || r.status >= 300 || !r.json) {
    throw new Error(`Tenor HTTP ${r.status}`);
  }
  return r.json;
}

async function giphyFetch(endpoint, params) {
  const qs = [`api_key=${encodeURIComponent(GIPHY_KEY)}`];
  for (const [k, v] of Object.entries(params || {})) {
    if (v !== undefined && v !== null && v !== "") {
      qs.push(`${encodeURIComponent(k)}=${encodeURIComponent(String(v))}`);
    }
  }
  const r = await httpGetJson(`https://api.giphy.com/v1/gifs${endpoint}?${qs.join("&")}`);
  if (r.status < 200 || r.status >= 300 || !r.json) {
    throw new Error(`Giphy HTTP ${r.status}`);
  }
  return r.json;
}

function mapTenorItem(item) {
  const mf = (item && item.media_formats) || {};
  const mp4 = mf.tinymp4 || mf.mp4 || mf.nanomp4;
  const gif = mf.tinygif || mf.gif || mf.nanogif;
  const dims = (mp4 && mp4.dims) || (gif && gif.dims) || [220, 200];
  return {
    id: String((item && item.id) || ""),
    title: String((item && (item.content_description || item.title)) || ""),
    url: String((item && (item.itemurl || item.url)) || ""),
    src: String((mp4 && mp4.url) || (gif && gif.url) || ""),
    gif_src: String((gif && gif.url) || ""),
    width: Number(dims[0]) || 220,
    height: Number(dims[1]) || 200,
    preview: String((gif && gif.url) || (mp4 && mp4.preview) || ""),
  };
}

function mapGiphyItem(g) {
  const imgs = (g && g.images) || {};
  const fh = imgs.fixed_height || {};
  const orig = imgs.original || {};
  const still = imgs.fixed_height_still || {};
  return {
    id: String((g && g.id) || ""),
    title: String((g && g.title) || ""),
    url: String((g && g.url) || ""),
    src: String(fh.mp4 || orig.mp4 || fh.url || orig.url || ""),
    gif_src: String(orig.url || fh.url || ""),
    width: Number(fh.width || orig.width || 220) || 220,
    height: Number(fh.height || orig.height || 200) || 200,
    preview: String(still.url || fh.url || orig.url || ""),
  };
}

function normalizeLocale(loc) {
  const s = String(loc || "en-US").trim();
  return s || "en-US";
}

function localeLang(loc) {
  const s = normalizeLocale(loc);
  if (s.toLowerCase() === "zh-cn" || s.toLowerCase() === "zh-tw") return s;
  return s.split(/[-_]/)[0] || "en";
}

if (phoenix.discord && typeof phoenix.discord.onRequest === "function") {
  const rm = phoenix.discord.onRequest({ pathPrefix: "/gifs/" }, async (req) => {
    if (libId !== null && phoenix.native) {
      try {
        const np = phoenix.native.call(libId, "gs_get_provider", "");
        if (np === "0" || np === "1" || np === "2") {
          const synced = PROVIDERS[Number(np)];
          if (synced !== activeProvider) activeProvider = synced;
        }
      } catch (_) {}
    }
    const prov = activeProvider;
    if (prov === "klipy") return undefined;

    const { pathname, query } = parsePathAndQuery(req && req.path);
    const limit = Math.max(1, Math.min(50, Number(query.limit) || 50));
    const locale = normalizeLocale(query.locale);

    try {
      if (pathname === "/gifs/select") {
        return { response: { status: 200, body: {} } };
      }

      if (pathname === "/gifs/search") {
        const q = String(query.q || "").trim();
        if (!q) return { response: { status: 200, body: [] } };
        stats.search++;
        if (prov === "tenor") {
          const data = await tenorFetch("/search", {
            q,
            limit,
            locale,
            media_filter: "tinymp4,tinygif,mp4,gif",
          });
          const items = Array.isArray(data.results) ? data.results.map(mapTenorItem).filter((x) => x.src) : [];
          return { response: { status: 200, body: items } };
        }
        const data = await giphyFetch("/search", {
          q,
          limit,
          lang: localeLang(locale),
        });
        const items = Array.isArray(data.data) ? data.data.map(mapGiphyItem).filter((x) => x.src) : [];
        return { response: { status: 200, body: items } };
      }

      if (pathname === "/gifs/categories") {
        stats.trending++;
        if (prov === "tenor") {
          const catsData = await tenorFetch("/categories", { type: "featured", locale });
          const categories = Array.isArray(catsData.tags)
            ? catsData.tags.map((t) => ({
                name: String(t.searchterm || t.name || "").replace(/^#/, ""),
                src: String(t.image || ""),
              })).filter((c) => c.name && c.src)
            : [];
          return { response: { status: 200, body: categories } };
        }
        const catsData = await giphyFetch("/categories", {});
        const categories = Array.isArray(catsData.data)
          ? catsData.data.map((c) => {
              const g = c.gif || {};
              const im = (g.images && (g.images.fixed_height || g.images.original)) || {};
              return { name: String(c.name || ""), src: String(im.url || "") };
            }).filter((c) => c.name && c.src)
          : [];
        return { response: { status: 200, body: categories } };
      }

      if (pathname === "/gifs/trending") {
        stats.trending++;
        const cacheKey = `${prov}:${locale}`;
        const cached = frontCache[cacheKey];
        if (cached && (Date.now() - cached.ts) < FRONT_CACHE_TTL_MS) {
          return { response: { status: 200, body: { categories: cached.categories, gifs: cached.gifs } } };
        }
        if (prov === "tenor") {
          const [catsData, trData] = await Promise.all([
            tenorFetch("/categories", { type: "featured", locale }),
            tenorFetch("/featured", { limit, locale, media_filter: "tinymp4,tinygif,mp4,gif" }),
          ]);
          const categories = Array.isArray(catsData.tags)
            ? catsData.tags.map((t) => ({
                name: String(t.searchterm || t.name || "").replace(/^#/, ""),
                src: String(t.image || ""),
              })).filter((c) => c.name && c.src)
            : [];
          const gifs = Array.isArray(trData.results) ? trData.results.map(mapTenorItem).filter((x) => x.src) : [];
          if (categories.length) frontCache[cacheKey] = { categories, gifs, ts: Date.now() };
          return { response: { status: 200, body: { categories, gifs } } };
        }
        const [catsData, trData] = await Promise.all([
          giphyFetch("/categories", {}),
          giphyFetch("/trending", { limit }),
        ]);
        const categories = Array.isArray(catsData.data)
          ? catsData.data.map((c) => {
              const g = c.gif || {};
              const im = (g.images && (g.images.fixed_height || g.images.original)) || {};
              return { name: String(c.name || ""), src: String(im.url || "") };
            }).filter((c) => c.name && c.src)
          : [];
        const gifs = Array.isArray(trData.data) ? trData.data.map(mapGiphyItem).filter((x) => x.src) : [];
        if (categories.length) frontCache[cacheKey] = { categories, gifs, ts: Date.now() };
        return { response: { status: 200, body: { categories, gifs } } };
      }

      if (pathname === "/gifs/trending-gifs") {
        stats.trending++;
        if (prov === "tenor") {
          const data = await tenorFetch("/featured", {
            limit,
            locale,
            media_filter: "tinymp4,tinygif,mp4,gif",
          });
          const items = Array.isArray(data.results) ? data.results.map(mapTenorItem).filter((x) => x.src) : [];
          return { response: { status: 200, body: items } };
        }
        const data = await giphyFetch("/trending", { limit });
        const items = Array.isArray(data.data) ? data.data.map(mapGiphyItem).filter((x) => x.src) : [];
        return { response: { status: 200, body: items } };
      }

      if (pathname === "/gifs/suggest") {
        const q = String(query.q || "").trim();
        if (!q) return { response: { status: 200, body: [] } };
        stats.suggest++;
        if (prov === "tenor") {
          const data = await tenorFetch("/search_suggestions", { q, limit: Math.min(limit, 10), locale });
          const tags = Array.isArray(data.results) ? data.results.map((s) => String(s)) : [];
          return { response: { status: 200, body: tags } };
        }
        const data = await giphyFetch("/search/tags", { q, limit: Math.min(limit, 10) });
        const tags = Array.isArray(data.data) ? data.data.map((t) => String(t.name || "")).filter(Boolean) : [];
        return { response: { status: 200, body: tags } };
      }
    } catch (e) {
      stats.errors++;
      phoenix.log.warn(`[gif-switcher] ${prov} ${pathname} error:`, e);
      return undefined;
    }

    return undefined;
  });
  if (typeof rm === "function") cleanups.push(rm);
} else {
  phoenix.log.warn("[gif-switcher] phoenix.discord.onRequest unavailable");
}

try {
  if (phoenix.commands && typeof phoenix.commands.register === "function") {
    const rm = phoenix.commands.register({
      name: "gifprovider",
      description: "Switch GIF provider (tenor, giphy, klipy) or show status",
      options: [
        { name: "provider", description: "tenor | giphy | klipy", type: "string", required: false },
      ],
      execute(args, ctx) {
        const arg = String(args || (ctx && ctx.options && ctx.options.provider) || "").trim().toLowerCase();
        if (arg === "tenor" || arg === "giphy" || arg === "klipy") {
          setProvider(arg, true);
          return;
        }
        const st = getStatusText();
        if (phoenix.ui && typeof phoenix.ui.toast === "function") {
          phoenix.ui.toast(st);
        }
        phoenix.log.info("[gif-switcher]", st);
      },
    });
    if (typeof rm === "function") cleanups.push(rm);
  }
} catch (e) {
  phoenix.log.warn("[gif-switcher] /gifprovider register failed:", e);
}

phoenix.onUnload(() => {
  if (pollTimer !== null) {
    clearInterval(pollTimer);
    pollTimer = null;
  }
  while (cleanups.length) {
    try { cleanups.pop()(); } catch (_) {}
  }
  libId = null;
});

(async () => {
  let saved = null;
  try {
    if (phoenix.storage && typeof phoenix.storage.get === "function") {
      saved = phoenix.storage.get("provider");
    }
  } catch (_) {}
  activeProvider = normalizeProvider(saved || settings.provider);
  if (!tenorCfg.key) {
    refreshTenorKey().catch(() => {});
  }
  if (!phoenix.native) {
    phoenix.log.info("[gif-switcher] waiting for native permission acceptance...");
    return;
  }
  try {
    libId = await phoenix.native.load(NATIVE_URL, NATIVE_SHA256);
    pushNativeConfig();
    pollTimer = setInterval(() => {
      if (libId === null || !phoenix.native) return;
      try {
        const res = phoenix.native.call(libId, "gs_poll_click", "");
        if (res === "0" || res === "1" || res === "2") {
          setProvider(PROVIDERS[Number(res)], true);
        }
      } catch (_) {}
    }, 50);
    phoenix.log.info(`[gif-switcher] v1.0.10 ready (provider=${PROVIDER_LABELS[activeProvider]})`);
  } catch (e) {
    phoenix.log.error("[gif-switcher] native init failed:", e);
  }
})();
