# План развития плагинов для Discord Phoenix (Sunbird)

Репозиторий для автообновления: **`sketch533/sunbird-plugins`** (`external.json` через GitHub Releases).

---

## Выполнено

### Кастомные плагины (13 шт.)
- **Без RVA Discord (не ломаются при обновлениях):**
  - `voice-chat-utilities` (`2.0.0`, чистый JS) — подменю ПКМ на голосовых каналах + `/vc-*`
  - `open-in-app` (`1.0.0`, native DLL `shell32.dll`) — открытие ссылок Spotify/Steam/Epic/Tidal/Apple Music в приложениях
  - `expression-manager` (`1.0.0`, zero-hook native DLL WinHTTP) — клонирование эмодзи и копирование ссылок
- **Нативные плагины с RVA (работают под Discord Phoenix `2.0.36116.0`, ожидают перевода на автопоиск):**
  - `volume-booster` (`1.2.0`) — перцептивная dB-кривая громкости + сняты `10.0f`-лимитеры + буст демок
  - `direct-file-download` (`1.0.0`) — прямое скачивание вложений на диск
  - `member-count-bar` (`1.1.1`) — плашка онлайн / всего / в войсе в списке участников
  - `whos-watching` (`2.0.2`) — панель зрителей стрима + ховер-тултип + копирование `<@id>`
  - `who-reacted` (`2.4.2`) — мини-аватарки в пилюлях реакций
  - `drag-favorite-gifs` (`1.0.5`) — перетаскивание избранных GIF в пикере
  - `image-zoom` (`1.4.3`) — лупа по зажатию ЛКМ + колесо
  - `mention-avatars` (`1.0.1`) — аватарки и иконки ролей в `@упоминаниях`
  - `scoped-font` (`1.1.0`) — кастомный шрифт только в сообщениях, никах и поле ввода
  - `modern-indicators` (`2.9.2`) — левые 2px полосы, перекраска иконок, Mana + Leyline

### Сторонние JS-плагины (установлены локально, вне этого репо)
- `show-hidden-channels.js`, `download-all-attachments.js`, `message-link-embeds.js`, `message-peek.js`

*(Удалён по запросу: `gif-collections`. Установлен в обычный Electron Vencord: `Questify`.)*

---

## Текущая дорожная карта: автообновление + автопоиск адресов

### Этап 1 — Репозиторий GitHub и автообновление (текущий)
- Публичный репозиторий `sketch533/sunbird-plugins` с `plugins.json`, `release.ps1` и GitHub Actions `.github/workflows/release.yml` (автосборка и публикация релиза по тегу `v*`).
- Первый релиз `v1.0.0` публикует 4 плагина: `voice-chat-utilities`, `open-in-app`, `expression-manager`, `volume-booster`.
- Все 12 `build.ps1` переведены на `$PSScriptRoot`, поддерживают `-NativeUrl`, `-OutDir`, `-NoDeploy` с сохранением локальной разработки.

### Этап 2 — Фундамент автопоиска (`common/sb_scan.h`)
- Header-only модуль `common/sb_scan.h`:
  1. **Уровень 1:** чтение `locators.json` от Sunbird (уже содержит часть адресов и смещений).
  2. **Уровень 2:** якорный PE-сканер `.text`/`.rdata`/`.pdata` для `Discord.exe` и `discord_media_core.dll` (строки → `LEA` → границы функции в `.pdata` → wildcard-паттерны внутри функции и чтение смещений из инструкций).
  3. **Уровень 3:** кэш `api->cached` / `api->cache` (`native-locators.json`) с проверкой `TimeDateStamp` + `SizeOfImage` отдельно для `Discord.exe` и `discord_media_core.dll`.
- Офлайн-тест `common/test_sb_scan.c` для проверки сканеров прямо по файлам с диска до запуска Discord.

### Этап 3 — Волна 1 (самые лёгкие, 1–3 RVA)
1. `direct-file-download` (1 RVA, 0 смещений) — пилот для проверки `sb_scan.h` и кэша
2. `member-count-bar` (1 RVA, 0 смещений)
3. `whos-watching` (2 RVA, 0 смещений)
4. `who-reacted` (3 RVA, 0 смещений)

### Этап 4 — Волна 2 (средние + медиа-DLL)
5. `volume-booster` (актуальные RVA в `Discord.exe` и `discord_media_core.dll` + 3 клампа `10.0f`; опционально обновить Linux-сборку `v1.2.0`)
6. `drag-favorite-gifs` (3 RVA + 3 смещения D3D11)
7. `image-zoom` (5 RVA + 5 смещений D3D11 / viewer)
8. `mention-avatars` (9 RVA, 0 смещений)

### Этап 5 — Волна 3 (самые тяжёлые)
9. `scoped-font` (проверка попадания в границы вызывающих функций через `.pdata` вместо точных `*_RET_RVA`)
10. `modern-indicators` (две ветки рендера Mana + Leyline)

> После перевода каждой волны у плагинов ставится `"publish": true` в `plugins.json`, поднимается `// @version` (требование semver в Sunbird) и выпускается новый тег `v*`.

---

## Отложено на потом (не в приоритете)
- **`DragFavoriteEmotes`** — перетаскивание/сортировка избранных эмодзи через `settings-proto/2`.
- **`PlainFolderIcon`** — сплошная иконка папки вместо сетки 2×2.
- **Опционально из Velacord:** `ZipPreview` (просмотр ZIP в чате), `OnePingPerDM` (один пинг на непрочитанный ЛС), `exact-timestamps` / `edited-time`.
- **Мелкие улучшения:** полировка плавности перетаскивания в `drag-favorite-gifs`.
