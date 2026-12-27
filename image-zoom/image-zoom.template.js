// @description Magnifying glass lens on opened images (hold LMB + scroll wheel to zoom, Shift+scroll to resize, like Vencord ImageZoom)
// @version 2.0.0
// @author Shamil
// @platform windows-x86_64
// @permissions native

const NATIVE_SHA256 = "__SHA256__";
const NATIVE_URL = "__NATIVE_URL__";

let libId = null;

function clampNum(v, lo, hi, fallback) {
  const n = Number(v);
  if (!Number.isFinite(n)) return fallback;
  return Math.max(lo, Math.min(hi, n));
}

const settings = phoenix.settings.define({
  enabled: {
    type: "switch",
    title: "Enable Image Zoom",
    description: "Hold left mouse button on an opened image for magnifying lens; scroll wheel zooms, Shift+scroll resizes lens",
    default: true,
    onChange: () => pushConfig(0),
  },
  square: {
    type: "switch",
    title: "Square Lens",
    description: "Use a square magnifying lens instead of a circle",
    default: false,
    onChange: () => pushConfig(0),
  },
  nearestNeighbour: {
    type: "switch",
    title: "Nearest Neighbour",
    description: "Use crisp pixel-art scaling instead of smooth filtering",
    default: false,
    onChange: () => pushConfig(0),
  },
  invertScroll: {
    type: "switch",
    title: "Invert Scroll",
    description: "Scroll up to zoom in (Vencord default)",
    default: true,
    onChange: () => pushConfig(0),
  },
  saveZoomValues: {
    type: "switch",
    title: "Save Zoom & Lens Size",
    description: "Remember last zoom level and lens size across sessions",
    default: true,
    onChange: () => pushConfig(0),
  },
  zoom: {
    type: "number",
    title: "Default Zoom (1-50)",
    default: 2,
    onChange: () => pushConfig(1),
  },
  size: {
    type: "number",
    title: "Default Lens Size in px (50-1500)",
    default: 560,
    onChange: () => pushConfig(1),
  },
  zoomSpeed: {
    type: "number",
    title: "Zoom Speed (0.1-5)",
    default: 0.9,
    onChange: () => pushConfig(0),
  },
  holdDelayMs: {
    type: "number",
    title: "Hold Delay in ms (0-1000, default 180)",
    description: "Short click uses Discord's built-in zoom; holding longer (or dragging) opens the magnifying lens. Set 0 for instant Vencord lens",
    default: 180,
    onChange: () => pushConfig(0),
  },
  showStatus: {
    type: "button",
    title: "Check hook status",
    onPress: () => {
      if (libId === null || !phoenix.native) {
        phoenix.ui.toast("ImageZoom: native DLL not loaded");
        return;
      }
      const st = phoenix.native.call(libId, "iz_status", "") || "(empty)";
      phoenix.log.info("[image-zoom]", st);
      phoenix.ui.toast(st);
    },
  },
  resetSaved: {
    type: "button",
    title: "Reset saved zoom & size",
    onPress: () => {
      if (libId === null || !phoenix.native) return;
      phoenix.native.call(libId, "iz_reset_saved", "");
      phoenix.ui.toast("ImageZoom: reset to 560px / 2.00x");
    },
  },
});

function pushConfig(applyValues) {
  if (libId === null || !phoenix.native) return;
  const en = settings.enabled ? 1 : 0;
  const sz = clampNum(settings.size, 50, 1500, 560);
  const zm = clampNum(settings.zoom, 1, 50, 2);
  const spd = clampNum(settings.zoomSpeed, 0.1, 5, 0.9);
  const sq = settings.square ? 1 : 0;
  const nn = settings.nearestNeighbour ? 1 : 0;
  const inv = settings.invertScroll ? 1 : 0;
  const save = settings.saveZoomValues ? 1 : 0;
  const holdMs = Math.round(clampNum(settings.holdDelayMs, 0, 1000, 180));
  try {
    phoenix.native.call(libId, "iz_set_config", `${en},${sz},${zm},${spd},${sq},${nn},${inv},${save},${applyValues ? 1 : 0},${holdMs}`);
  } catch (_) {}
}

phoenix.onUnload(() => {
  libId = null;
});

(async () => {
  if (!phoenix.native) {
    phoenix.log.info("[image-zoom] waiting for native permission acceptance...");
    return;
  }
  try {
    libId = await phoenix.native.load(NATIVE_URL, NATIVE_SHA256);
    pushConfig(0);
  } catch (e) {
    phoenix.log.error("[image-zoom] init failed:", e);
  }
})();
