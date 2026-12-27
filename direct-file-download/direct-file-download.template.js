// @description Directly download Discord attachments to disk instead of opening them in the browser
// @version 2.0.0
// @author Shamil
// @platform windows-x86_64
// @permissions native

const NATIVE_SHA256 = "__SHA256__";
const NATIVE_URL = "__NATIVE_URL__";

const ALLOWED_HOSTS = ["cdn.discordapp.com", "media.discordapp.net"];

let libId = null;
let alive = true;
let pollTimer = null;
const cleanups = [];

const settings = phoenix.settings.define({
  enabled: {
    type: "switch",
    title: "Intercept attachment opens",
    description: "Download Discord attachments directly instead of opening the browser (zero conflict with OpenInApp)",
    default: true,
    onChange: () => pushConfig(),
  },
  allDiscordCdn: {
    type: "switch",
    title: "Also intercept other Discord CDN media",
    description: "Directly save emojis, stickers, avatars, icons, and banners when opened",
    default: false,
    onChange: () => pushConfig(),
  },
  fallbackToBrowser: {
    type: "switch",
    title: "Fallback to browser on error",
    description: "Open the URL in your browser if direct download fails",
    default: true,
    onChange: () => pushConfig(),
  },
  downloadDir: {
    type: "text",
    title: "Custom download folder",
    description: "Leave empty to use your Windows Downloads folder",
    default: "",
    onChange: () => pushConfig(),
  },
  showToasts: {
    type: "switch",
    title: "Show download notifications",
    description: "Display a toast when a file finishes downloading or fails",
    default: true,
  },
  showStatus: {
    type: "button",
    title: "Check hook status",
    onPress: () => {
      if (libId === null || !phoenix.native) {
        phoenix.ui.toast("DirectFileDownload: native DLL not loaded");
        return;
      }
      const st = phoenix.native.call(libId, "dfd_status", "") || "(empty)";
      phoenix.log.info("[direct-file-download]", st);
      phoenix.ui.toast(st);
    },
  },
});

function isAllowedDiscordUrl(url) {
  if (typeof url !== "string") return false;
  if (!/^https:\/\//i.test(url)) return false;
  const rest = url.slice(8);
  const end = rest.search(/[/?#]/);
  let auth = end === -1 ? rest : rest.slice(0, end);
  const at = auth.lastIndexOf("@");
  if (at !== -1) auth = auth.slice(at + 1);
  const colon = auth.indexOf(":");
  const host = (colon === -1 ? auth : auth.slice(0, colon)).toLowerCase();
  return ALLOWED_HOSTS.includes(host);
}

function fileNameFromUrl(url) {
  try {
    const clean = String(url || "").split(/[?#]/)[0];
    const seg = clean.slice(clean.lastIndexOf("/") + 1);
    return decodeURIComponent(seg) || "attachment";
  } catch (_) {
    const clean = String(url || "").split(/[?#]/)[0];
    return clean.slice(clean.lastIndexOf("/") + 1) || "attachment";
  }
}

function shortName(name, max = 42) {
  const s = String(name || "attachment");
  if (s.length <= max) return s;
  const dot = s.lastIndexOf(".");
  if (dot > 0 && s.length - dot <= 8) {
    const ext = s.slice(dot);
    return s.slice(0, Math.max(8, max - ext.length - 1)) + "…" + ext;
  }
  return s.slice(0, max - 1) + "…";
}

function formatBytes(n) {
  const num = Number(n) || 0;
  if (num < 1024) return `${num} B`;
  if (num < 1024 * 1024) return `${(num / 1024).toFixed(1)} KB`;
  if (num < 1024 * 1024 * 1024) return `${(num / (1024 * 1024)).toFixed(2)} MB`;
  return `${(num / (1024 * 1024 * 1024)).toFixed(2)} GB`;
}

function extractDiscordFiles(message) {
  if (!message || typeof message !== "object") return [];
  const out = [];
  const seen = new Set();

  const push = (url, name) => {
    if (!url || !isAllowedDiscordUrl(url) || seen.has(url)) return;
    seen.add(url);
    out.push({ url, name: name || fileNameFromUrl(url) });
  };

  if (Array.isArray(message.attachments)) {
    for (const att of message.attachments) {
      const url = isAllowedDiscordUrl(att?.url) ? att.url : isAllowedDiscordUrl(att?.proxy_url) ? att.proxy_url : null;
      if (url) push(url, att?.filename);
    }
  }

  if (Array.isArray(message.embeds)) {
    for (const emb of message.embeds) {
      for (const key of ["video", "image", "thumbnail"]) {
        const part = emb?.[key];
        if (!part) continue;
        const url = isAllowedDiscordUrl(part.url) ? part.url : isAllowedDiscordUrl(part.proxy_url) ? part.proxy_url : null;
        if (url) {
          push(url, fileNameFromUrl(url));
          break;
        }
      }
    }
  }

  return out;
}

function pushConfig() {
  if (libId === null || !phoenix.native) return;
  const en = settings.enabled ? 1 : 0;
  const all = settings.allDiscordCdn ? 1 : 0;
  const fb = settings.fallbackToBrowser ? 1 : 0;
  const dir = String(settings.downloadDir || "").trim().replace(/[\r\n]/g, "");
  try {
    phoenix.native.call(libId, "dfd_set_config", `${en},${all},${fb},${dir}`);
  } catch (_) {}
}

function startDownload(file) {
  if (libId === null || !phoenix.native) {
    phoenix.ui.toast("DirectFileDownload: native DLL not loaded");
    return false;
  }
  const res = phoenix.native.call(libId, "dfd_download", file.url) || "";
  if (res === "ok") {
    if (settings.showToasts) {
      phoenix.ui.toast(`Downloading ${shortName(file.name, 36)}…`);
    }
    return true;
  }
  phoenix.ui.toast(`Download error: ${res}`);
  return false;
}

function pollEvents() {
  if (!alive || libId === null || !phoenix.native) return;
  let raw = "";
  try {
    raw = phoenix.native.call(libId, "dfd_poll_events", "") || "";
  } catch (_) {
    return;
  }
  if (!raw) return;
  const lines = raw.split("\n");
  for (const line of lines) {
    if (!line) continue;
    const [kind, name, detail] = line.split("|");
    if (kind === "OK") {
      phoenix.log.info("[direct-file-download] saved", name, detail);
      if (settings.showToasts) {
        phoenix.ui.toast(`Saved ${shortName(name, 34)} (${formatBytes(detail)})`);
      }
    } else if (kind === "ERR") {
      phoenix.log.warn("[direct-file-download] failed", name, detail);
      if (settings.showToasts) {
        phoenix.ui.toast(`Failed ${shortName(name, 28)}: ${detail}`);
      }
    }
  }
}

try {
  const removeAction = phoenix.ui.addMessageAction({
    label: "Direct Download",
    icon: "Download",
    priority: 10,
    visible: (ctx) => extractDiscordFiles(ctx?.message).length > 0,
    async onPress(ctx) {
      const files = extractDiscordFiles(ctx?.message);
      if (files.length === 0) {
        phoenix.ui.toast("No Discord attachments found");
        return;
      }
      if (files.length === 1) {
        startDownload(files[0]);
        return;
      }
      const options = [
        `Download All (${files.length} files)`,
        ...files.map((f) => shortName(f.name, 40)),
      ];
      const idx = await phoenix.ui.choose({
        title: "Direct Download",
        options,
      });
      if (idx === null || idx === undefined || idx < 0) return;
      if (idx === 0) {
        let count = 0;
        for (const f of files) {
          if (startDownload(f)) count++;
        }
        if (settings.showToasts && count > 0) {
          phoenix.ui.toast(`Queued ${count} downloads`);
        }
      } else if (files[idx - 1]) {
        startDownload(files[idx - 1]);
      }
    },
  });
  if (typeof removeAction === "function") cleanups.push(removeAction);
} catch (e) {
  phoenix.log.error("[direct-file-download] addMessageAction failed:", e);
}

try {
  if (phoenix.commands && typeof phoenix.commands.register === "function") {
    const removeCmd = phoenix.commands.register({
      name: "dfd",
      description: "Show DirectFileDownload status",
      execute(ctx) {
        if (libId === null || !phoenix.native) {
          ctx?.reply?.("DirectFileDownload: native DLL not loaded");
          return;
        }
        const st = phoenix.native.call(libId, "dfd_status", "") || "(empty)";
        ctx?.reply?.(st);
      },
    });
    if (typeof removeCmd === "function") cleanups.push(removeCmd);
  }
} catch (e) {
  phoenix.log.warn("[direct-file-download] /dfd register failed:", e);
}

phoenix.onUnload(() => {
  alive = false;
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
  if (!phoenix.native) {
    phoenix.log.info("[direct-file-download] waiting for native permission acceptance...");
    return;
  }
  try {
    libId = await phoenix.native.load(NATIVE_URL, NATIVE_SHA256);
    pushConfig();
    pollTimer = setInterval(pollEvents, 1000);
    phoenix.log.info("[direct-file-download] v2.0.0 ready");
  } catch (e) {
    phoenix.log.error("[direct-file-download] init failed:", e);
  }
})();
