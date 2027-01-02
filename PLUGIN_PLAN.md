# План развития плагинов для Discord Phoenix (Sunbird)

Репозиторий для автообновления: **`sketch533/sunbird-plugins`** (`external.json` через GitHub Releases).

---

## Выполнено (релиз `v1.7.0`, 17 плагинов)

### Чистые JS-плагины (без RVA Discord)
- `voice-chat-utilities` (`2.0.0`) — подменю ПКМ на голосовых каналах + `/vc-*`
- `edited-time` (`1.0.0`) — точное время редактирования сообщений (до секунд), фильтр быстрых правок, показ дельты времени
- `zip-preview` (`1.0.0`) — предпросмотр `.zip` вложений через HTTP `Range` без полного скачивания (чистый JS EOCD/CD + RFC 1951 inflate, предупреждения об исполняемых/двойных расширениях и `../`, двухпанельный просмотрщик текста)

### Нативные плагины без хуков Discord (не ломаются при обновлениях)
- `open-in-app` (`1.0.0`, `shell32.dll`) — открытие ссылок Spotify/Steam/Epic/Tidal/Apple Music в приложениях
- `expression-manager` (`1.0.0`, WinHTTP) — клонирование эмодзи и копирование ссылок

### Нативные плагины с автопоиском RVA (`common/sb_scan.h` + кэш `native-locators.json`)
- **Волна 1:**
  - `direct-file-download` — прямое скачивание вложений на диск
  - `member-count-bar` — плашка онлайн / всего / в войсе в списке участников
  - `whos-watching` — панель зрителей стрима + ховер-тултип + копирование `<@id>`
  - `custom-who-reacted` — мини-аватарки в пилюлях реакций
- **Волна 2:**
  - `volume-booster` — перцептивная dB-кривая громкости + сняты `10.0f`-лимитеры + буст демок
  - `drag-favorite-gifs` (`2.0.1`) — плавное перетаскивание избранных GIF (QPC-таймер, живой `GetCursorPos`, сохранение точки захвата, SDF скругления + тень, фикс соседнего swap)
  - `custom-image-zoom` — лупа по зажатию ЛКМ + колесо
  - `custom-mention-avatars` — аватарки и иконки ролей в `@упоминаниях`
- **Волна 3:**
  - `scoped-font` — кастомный шрифт только в сообщениях, никах и поле ввода
  - `modern-indicators` (`3.0.3`) — левые 2px полосы, перекраска иконок в Mana **и Leyline** (`ley_ch_icon`), нативный hover, войс-блоки
  - `gif-switcher` (`1.0.10`) — резервный переключатель провайдеров GIF (основной — официальный `gif-provider-switcher`)
- **Волна 4:**
  - `drag-favorite-emotes` (`1.0.0`) — перетаскивание избранных эмодзи в пикере + `/fav-emotes` интерактивный порядок (через `settings-proto/2`, `FrecencyUserSettings` поле `5`)

### Официальные аналоги из встроенного каталога Sunbird (не дублируем)
- `one-ping-per-dm` (аналог `OnePingPerDM`)
- `custom-timestamps` (аналог `exact-timestamps`)
- `gif-provider-switcher` (исправлен в Sunbird `v0.9.0`)

*(Не планируются: `PlainFolderIcon`, обновление `volume-booster-linux`. Удалён ранее: `gif-collections`.)*
