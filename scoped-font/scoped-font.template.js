// @description Scoped custom font (JetBrains Mono) only in messages, usernames, quotes, code, and composer input (matching Vencord font.theme.css)
// @version 1.1.0
// @author Shamil
// @platform windows-x86_64
// @permissions native

const NATIVE_SHA256 = "__SHA256__";
const NATIVE_URL = "__NATIVE_URL__";

let libId = null;
const cleanups = [];

const settings = phoenix.settings.define({
  enabled: {
    type: "switch",
    title: "Enable scoped custom font",
    description: "Apply custom font only where Vencord font.theme.css applies it; leave the rest of the UI on default gg sans",
    default: true,
    onChange: () => applyAll(),
  },
  fontFamily: {
    type: "text",
    title: "Font family",
    description: "Installed Windows font family name (default: JetBrains Mono)",
    default: "JetBrains Mono",
    onChange: () => applyAll(),
  },
  messages: {
    type: "switch",
    title: "Messages & blockquotes",
    description: "Apply font to message content and quotes",
    default: true,
    onChange: () => applyAll(),
  },
  usernames: {
    type: "switch",
    title: "Message usernames",
    description: "Apply font to author names in message headers",
    default: true,
    onChange: () => applyAll(),
  },
  memberNames: {
    type: "switch",
    title: "Member list usernames",
    description: "Apply font to usernames in the right-hand member list",
    default: true,
    onChange: () => applyAll(),
  },
  activityNames: {
    type: "switch",
    title: "Activity card usernames",
    description: "Apply font to usernames on Activity cards in the right-hand member list",
    default: true,
    onChange: () => applyAll(),
  },
  voiceNames: {
    type: "switch",
    title: "Voice channel usernames",
    description: "Apply font to participant names under voice channels",
    default: true,
    onChange: () => applyAll(),
  },
  friendNames: {
    type: "switch",
    title: "Friends list usernames",
    description: "Apply font to usernames in Home -> Friends list",
    default: true,
    onChange: () => applyAll(),
  },
  boldUsernames: {
    type: "switch",
    title: "Bold usernames (weight 700)",
    description: "Match Vencord font.theme.css bold styling for usernames",
    default: true,
    onChange: () => applyAll(),
  },
  composer: {
    type: "switch",
    title: "Composer input box",
    description: "Apply font to the message typing box",
    default: true,
    onChange: () => applyAll(),
  },
  codeBlocks: {
    type: "switch",
    title: "Code & inline code",
    description: "Override gg sans mono using Sunbird's built-in font override (keeps main UI font untouched)",
    default: true,
    onChange: () => applyAll(),
  },
  messageFontSize: {
    type: "number",
    title: "Message font size (px, 0 = default)",
    description: "0 = native 16px (matches Vencord font.theme.css where 15px without !important is overridden by Discord's 1rem)",
    default: 0,
    onChange: () => applyAll(),
  },
  composerFontSize: {
    type: "number",
    title: "Composer font size (px, 0 = default)",
    description: "Vencord font.theme.css uses 15px",
    default: 15,
    onChange: () => applyAll(),
  },
  showStatus: {
    type: "button",
    title: "Check status",
    onPress: () => {
      const msg = getStatusText();
      phoenix.log.info("[scoped-font]", msg);
      phoenix.ui.toast(msg);
    },
  },
});

function getStatusText() {
  if (libId === null || !phoenix.native) {
    return "ScopedFont: native DLL not loaded";
  }
  const st = phoenix.native.call(libId, "sf_status", "") || "(empty)";
  const fam = String(settings.fontFamily || "JetBrains Mono").trim();
  let installed = "?";
  try {
    if (phoenix.fonts && typeof phoenix.fonts.list === "function") {
      const list = phoenix.fonts.list();
      installed = list.some((f) => String(f).toLowerCase() === fam.toLowerCase()) ? "yes" : "no";
    }
  } catch (_) {}
  return `${st} | installed=${installed}`;
}

function applyMonoFont() {
  if (!phoenix.fonts || typeof phoenix.fonts.set !== "function") return;
  const fam = String(settings.fontFamily || "").trim();
  try {
    if (settings.enabled && settings.codeBlocks && fam) {
      // Keep main = "" so global UI stays on Discord's default gg sans!
      phoenix.fonts.set({ main: "", mono: fam });
    } else if (typeof phoenix.fonts.clear === "function") {
      phoenix.fonts.clear();
    }
  } catch (e) {
    phoenix.log.warn("[scoped-font] phoenix.fonts error:", e);
  }
}

function pushNativeConfig() {
  if (libId === null || !phoenix.native) return;
  const en = settings.enabled ? 1 : 0;
  const msg = settings.messages ? 1 : 0;
  const usr = settings.usernames ? 1 : 0;
  const mem = settings.memberNames ? 1 : 0;
  const act = settings.activityNames ? 1 : 0;
  const vc = settings.voiceNames ? 1 : 0;
  const fr = settings.friendNames ? 1 : 0;
  const bld = settings.boldUsernames ? 1 : 0;
  const cmp = settings.composer ? 1 : 0;
  const msz = Math.max(0, Math.min(64, Number(settings.messageFontSize) || 0));
  const csz = Math.max(0, Math.min(64, Number(settings.composerFontSize) || 0));
  const fam = String(settings.fontFamily || "JetBrains Mono").trim().replace(/[\r\n]/g, "");
  try {
    phoenix.native.call(libId, "sf_set_config", `${en},${msg},${usr},${mem},${act},${vc},${fr},${bld},${cmp},${msz},${csz},${fam}`);
  } catch (_) {}
}

function applyAll() {
  applyMonoFont();
  pushNativeConfig();
}

try {
  if (phoenix.commands && typeof phoenix.commands.register === "function") {
    const rm = phoenix.commands.register({
      name: "sfont",
      description: "Show ScopedFont status",
      execute(ctx) {
        ctx?.reply?.(getStatusText());
      },
    });
    if (typeof rm === "function") cleanups.push(rm);
  }
} catch (e) {
  phoenix.log.warn("[scoped-font] /sfont register failed:", e);
}

phoenix.onUnload(() => {
  try {
    if (phoenix.fonts && typeof phoenix.fonts.clear === "function") {
      phoenix.fonts.clear();
    }
  } catch (_) {}
  while (cleanups.length) {
    try { cleanups.pop()(); } catch (_) {}
  }
  libId = null;
});

(async () => {
  applyMonoFont();
  if (!phoenix.native) {
    phoenix.log.info("[scoped-font] waiting for native permission acceptance...");
    return;
  }
  try {
    libId = await phoenix.native.load(NATIVE_URL, NATIVE_SHA256);
    pushNativeConfig();
    phoenix.log.info("[scoped-font] v1.1.0 ready");
  } catch (e) {
    phoenix.log.error("[scoped-font] init failed:", e);
  }
})();
