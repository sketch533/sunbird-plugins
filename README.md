# sunbird-plugins

Custom plugins for **Discord Phoenix (Sunbird)** with automatic updates via GitHub Releases (`external.json`).

## Как подключить (RU)

1. Открой Discord Phoenix → **Settings** → **Sunbird** → **Plugins** → **Repositories**.
2. Добавь репозиторий:
   ```text
   sketch533/sunbird-plugins
   ```
3. Установи нужные плагины из появившегося списка. Для плагинов с нативной DLL Sunbird один раз попросит подтвердить загрузку нативного кода (и повторно — только если обновится SHA-256 DLL).

## How to add (EN)

1. Open Discord Phoenix → **Settings** → **Sunbird** → **Plugins** → **Repositories**.
2. Add:
   ```text
   sketch533/sunbird-plugins
   ```
3. Install the plugins you want from the repository catalog. Native plugins require one-time consent per DLL SHA-256.

---

## Published plugins (`external.json`)

| Plugin | Type | Platform | Description |
|---|---|---|---|
| `voice-chat-utilities` | JS | All | Right-click submenu on voice channels (mention, disconnect, mute, deafen, move all) + `/vc-*` commands |
| `open-in-app` | Native DLL | `windows-x86_64` | Open Spotify, Steam, Epic Games, Tidal, and Apple Music links in desktop apps |
| `expression-manager` | Native DLL | `windows-x86_64` | Clone custom emojis from messages to your servers and copy emoji/sticker links |
| `volume-booster` | Native DLL | `windows-x86_64` | Perceptual dB voice & stream volume booster above 200% (up to `200% * multiplier`) |

> Остальные кастомные плагины из репозитория (`direct-file-download`, `member-count-bar`, `whos-watching`, `who-reacted`, `drag-favorite-gifs`, `image-zoom`, `mention-avatars`, `scoped-font`, `modern-indicators`) временно не публикуются в `external.json` — они добавляются волнами после перевода на динамический автопоиск адресов (`common/sb_scan.h`).

---

## Releases & Updates

- **Важно про версии:** Sunbird проверяет обновления из репозитория по semver (`// @version`). Перед выпуском нового релиза обязательно увеличивай `// @version` у изменённых плагинов (например, `1.2.0` → `1.2.1`), иначе клиент пропустит обновление.
- **Локальная сборка релиза (без деплоя в Discord):**
  ```powershell
  pwsh -NoProfile -File .\release.ps1 -Tag v1.0.0
  ```
  Опционально: `-All` (собрать все 13 плагинов), `-Only name1,name2`, `-OutDir <path>`, `-Repo owner/repo`.
- **Автоматический релиз через GitHub Actions:**
  При пуше тега вида `v*` workflow [`.github/workflows/release.yml`](.github/workflows/release.yml) собирает плагины на `windows-latest` с Zig `0.17.1`, прогоняет встроенные unit-тесты и `node --check`, генерирует `external.json` и публикует GitHub Release (как `latest`).
- **Локальная разработка:** запуск `<plugin>\build.ps1` без аргументов сохраняет прежнее поведение (собирает DLL, проверяет тесты и раскладывает файлы в `%LOCALAPPDATA%\DiscordPhoenix\sunbird\`).
