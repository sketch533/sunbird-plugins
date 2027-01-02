// @description Modern Indicators (port of LuckFire's theme): crisp 2px left accent bars, tinted SVG icons, native hover, and voice blocks
// @version 3.0.3
// @author Shamil
// @platform windows-x86_64
// @permissions gateway discord native

const NATIVE_SHA256 = "__SHA256__";
const NATIVE_URL = "__NATIVE_URL__";

let libId = null;
let alive = true;
let lastPayload = "";

function parseHex(str, fallback) {
  const clean = String(str || "").trim().replace(/^#/, "");
  return /^[0-9a-fA-F]{6}$/.test(clean) ? clean.toLowerCase() : fallback;
}

function clampPct(v, fb) {
  const n = Number(v);
  return Number.isFinite(n) ? Math.max(0, Math.min(100, Math.round(n))) : fb;
}

const settings = phoenix.settings.define({
  enabled: {
    type: "switch",
    title: "Enable Modern Indicators",
    description: "Port of LuckFire's Modern Indicators on native GPUI rows",
    default: true,
    onChange: () => pushConfig(),
  },
  tintIcons: {
    type: "switch",
    title: "Tint channel SVG icons",
    description: "Matches .link svg { color: var(--indicator-*-border) }",
    default: true,
    onChange: () => pushConfig(),
  },
  styleVoiceUsers: {
    type: "switch",
    title: "Extend indicator over voice participants",
    description: "Continuous bar & background over users in your active voice channel",
    default: true,
    onChange: () => pushConfig(),
  },
  borderWidth: {
    type: "number",
    title: "Indicator border size (px)",
    default: 2,
    onChange: () => pushConfig(),
  },
  rounding: {
    type: "number",
    title: "Corner rounding (px)",
    default: 0,
    onChange: () => pushConfig(),
  },
  selectedColor: {
    type: "text",
    title: "Selected color (#RRGGBB)",
    default: "#7b82cf",
    onChange: () => pushConfig(),
  },
  unreadColor: {
    type: "text",
    title: "Unread color (#RRGGBB)",
    default: "#c2c2d9",
    onChange: () => pushConfig(),
  },
  mentionColor: {
    type: "text",
    title: "Mention color (#RRGGBB)",
    default: "#fa777c",
    onChange: () => pushConfig(),
  },
  connectedColor: {
    type: "text",
    title: "Voice connected color (#RRGGBB)",
    default: "#a2cbad",
    onChange: () => pushConfig(),
  },
  bgOpacity: {
    type: "number",
    title: "Background opacity (%)",
    default: 15,
    onChange: () => pushConfig(),
  },
  hoverOpacity: {
    type: "number",
    title: "Hover background opacity (%)",
    default: 25,
    onChange: () => pushConfig(),
  },
  unreadBgOpacity: {
    type: "number",
    title: "Unread background opacity (%)",
    default: 5,
    onChange: () => pushConfig(),
  },
  unreadHoverOpacity: {
    type: "number",
    title: "Unread hover opacity (%)",
    default: 10,
    onChange: () => pushConfig(),
  },
  showStatus: {
    type: "button",
    title: "Check native hook status",
    onPress: () => {
      if (libId === null || !phoenix.native) {
        phoenix.ui.toast("Modern Indicators: native DLL not loaded");
        return;
      }
      const st = phoenix.native.call(libId, "mi_status", "") || "(empty)";
      phoenix.log.info("[modern-indicators]", st);
      phoenix.ui.toast(st);
    },
  },
});

function pushConfig() {
  if (libId === null || !phoenix.native) return;
  const en = settings.enabled ? 1 : 0;
  const tint = settings.tintIcons ? 1 : 0;
  const vu = settings.styleVoiceUsers ? 1 : 0;
  const bw = Math.max(0, Math.min(10, Number(settings.borderWidth) || 0));
  const rd = Math.max(0, Math.min(20, Number(settings.rounding) || 0));
  const cUnr = parseHex(settings.unreadColor, "c2c2d9");
  const cSel = parseHex(settings.selectedColor, "7b82cf");
  const cMen = parseHex(settings.mentionColor, "fa777c");
  const cVoc = parseHex(settings.connectedColor, "a2cbad");
  const bgA = clampPct(settings.bgOpacity, 15);
  const hovA = clampPct(settings.hoverOpacity, 25);
  const uBgA = clampPct(settings.unreadBgOpacity, 5);
  const uHovA = clampPct(settings.unreadHoverOpacity, 10);
  const arg = `${en},${tint},${vu},${bw},${rd},${cUnr},${cSel},${cMen},${cVoc},${bgA},${hovA},${uBgA},${uHovA}`;
  try { phoenix.native.call(libId, "mi_set_config", arg); } catch (_) {}
}

async function syncDmAndVoiceSeed() {
  if (libId === null || !phoenix.native) return;
  const lines = [];
  try {
    const st = await phoenix.discord.command("get_state", {});
    const vc = st?.voice?.channel_id;
    if (vc && /^\d{15,20}$/.test(String(vc))) lines.push(`V ${vc}`);
  } catch (_) {}

  try {
    const list = await phoenix.discord.command("list_unread_channels", {});
    if (Array.isArray(list)) {
      for (const item of list) {
        const id = String(item.channel_id ?? item.id ?? "");
        if (!/^\d{15,20}$/.test(id)) continue;
        const mentions = Number(item.mentions ?? item.mention_count ?? 0);
        const st = mentions > 0 ? 3 : 1;
        lines.push(`${item.guild_id ? "C" : "D"} ${id} ${st}`);
      }
    }
  } catch (_) {}

  const payload = lines.join("\n");
  if (payload === lastPayload) return;
  lastPayload = payload;
  try { phoenix.native.call(libId, "mi_set_states", payload); } catch (_) {}
}

phoenix.onUnload(() => {
  alive = false;
  libId = null;
});

(async () => {
  if (!phoenix.native) {
    phoenix.log.info("[modern-indicators] waiting for native permission acceptance...");
    return;
  }
  try {
    libId = await phoenix.native.load(NATIVE_URL, NATIVE_SHA256);
    pushConfig();
    await syncDmAndVoiceSeed();

    while (alive) {
      await phoenix.sleep(1500);
      if (!alive) break;
      await syncDmAndVoiceSeed();
    }
  } catch (e) {
    phoenix.log.error("[modern-indicators] init failed:", e);
  }
})();
