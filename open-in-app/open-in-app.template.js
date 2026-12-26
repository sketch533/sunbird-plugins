// @description Open Spotify, Steam, Epic Games, Tidal and Apple Music links in their desktop apps instead of your browser (port of Vencord OpenInApp)
// @version 1.0.0
// @author Shamil
// @platform windows-x86_64
// @permissions native

const NATIVE_SHA256 = "__SHA256__";
const NATIVE_URL = "__NATIVE_URL__";

let libId = null;

const settings = phoenix.settings.define({
  spotify: {
    type: "switch",
    title: "Spotify",
    description: "Open Spotify links in the Spotify app",
    default: true,
    onChange: () => pushConfig(),
  },
  steam: {
    type: "switch",
    title: "Steam",
    description: "Open Steam links in the Steam app",
    default: true,
    onChange: () => pushConfig(),
  },
  epic: {
    type: "switch",
    title: "Epic Games",
    description: "Open Epic Games Store links in the Epic Games Launcher",
    default: true,
    onChange: () => pushConfig(),
  },
  tidal: {
    type: "switch",
    title: "Tidal",
    description: "Open Tidal links in the Tidal app",
    default: true,
    onChange: () => pushConfig(),
  },
  itunes: {
    type: "switch",
    title: "iTunes / Apple Music",
    description: "Open Apple Music links in iTunes",
    default: true,
    onChange: () => pushConfig(),
  },
  onlyIfInstalled: {
    type: "switch",
    title: "Only if app is installed",
    description: "Fall back to browser if the desktop app URI protocol is not registered in Windows",
    default: true,
    onChange: () => pushConfig(),
  },
  showStatus: {
    type: "button",
    title: "Check hook status",
    onPress: () => {
      if (libId === null || !phoenix.native) {
        phoenix.ui.toast("OpenInApp: native DLL not loaded");
        return;
      }
      const st = phoenix.native.call(libId, "oia_status", "") || "(empty)";
      phoenix.log.info("[open-in-app]", st);
      phoenix.ui.toast(st);
    },
  },
});

function pushConfig() {
  if (libId === null || !phoenix.native) return;
  let flags = 0;
  if (settings.spotify) flags |= 1;
  if (settings.steam)   flags |= 2;
  if (settings.epic)    flags |= 4;
  if (settings.tidal)   flags |= 8;
  if (settings.itunes)  flags |= 16;
  const chk = settings.onlyIfInstalled ? 1 : 0;
  try {
    phoenix.native.call(libId, "oia_set_config", `${flags},${chk}`);
  } catch (_) {}
}

phoenix.onUnload(() => {
  libId = null;
});

(async () => {
  if (!phoenix.native) {
    phoenix.log.info("[open-in-app] waiting for native permission acceptance...");
    return;
  }
  try {
    libId = await phoenix.native.load(NATIVE_URL, NATIVE_SHA256);
    pushConfig();
  } catch (e) {
    phoenix.log.error("[open-in-app] init failed:", e);
  }
})();
