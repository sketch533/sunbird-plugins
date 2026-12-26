// @description Allows setting user voice & stream volume above 200% (up to 200% * multiplier, perceptual dB boost like Vencord VolumeBooster)
// @version 1.2.0
// @author Shamil
// @platform windows-x86_64
// @permissions native

const NATIVE_SHA256 = "__SHA256__";
const NATIVE_URL = "__NATIVE_URL__";

let libId = null;

function clampMult(v) {
  const n = Number(v);
  if (!Number.isFinite(n)) return 5;
  return Math.max(1, Math.min(5, Math.round(n * 2) / 2));
}

const settings = phoenix.settings.define({
  enabled: {
    type: "switch",
    title: "Enable Volume Booster",
    description: "Scale User Volume and Stream Volume sliders above 200% using the multiplier below",
    default: true,
    onChange: () => pushConfig(),
  },
  boostStreams: {
    type: "switch",
    title: "Boost Stream Volume (right-click streams)",
    description: "Also allow boosting screen share / stream volume above 200% in stream right-click menus",
    default: true,
    onChange: () => pushConfig(),
  },
  multiplier: {
    type: "number",
    title: "Volume Multiplier (1-5, default 5 = 1000%)",
    description: "200% * multiplier (Vencord setting: 5 -> 1000% max)",
    default: 5,
    onChange: () => pushConfig(),
  },
  showStatus: {
    type: "button",
    title: "Check hook status",
    onPress: () => {
      if (libId === null || !phoenix.native) {
        phoenix.ui.toast("VolumeBooster: native DLL not loaded");
        return;
      }
      const st = phoenix.native.call(libId, "vb_status", "") || "(empty)";
      phoenix.log.info("[volume-booster]", st);
      phoenix.ui.toast(st);
    },
  },
  clearSaved: {
    type: "button",
    title: "Reset all saved >200% boosts",
    onPress: () => {
      if (libId === null || !phoenix.native) return;
      phoenix.native.call(libId, "vb_clear_boosts", "");
      phoenix.ui.toast("VolumeBooster: saved >200% volumes cleared");
    },
  },
});

function pushConfig() {
  if (libId === null || !phoenix.native) return;
  const en = settings.enabled ? 1 : 0;
  const mult = clampMult(settings.multiplier);
  const streams = settings.boostStreams ? 1 : 0;
  try {
    phoenix.native.call(libId, "vb_set_config", `${en},${mult},${streams}`);
  } catch (_) {}
}

phoenix.onUnload(() => {
  libId = null;
});

(async () => {
  if (!phoenix.native) {
    phoenix.log.info("[volume-booster] waiting for native permission acceptance...");
    return;
  }
  try {
    libId = await phoenix.native.load(NATIVE_URL, NATIVE_SHA256);
    pushConfig();
  } catch (e) {
    phoenix.log.error("[volume-booster] init failed:", e);
  }
})();
