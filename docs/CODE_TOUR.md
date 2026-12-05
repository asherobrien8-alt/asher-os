# Code tour: what is what

Asher OS is Rockbox with a new front end. Almost all Asher OS code is in
`source/apps/asher/`. Everything else under `source/` is Rockbox, with small
hooks added (listed at the bottom).

## Start here

| If you want to change... | Open |
|---|---|
| The home screen (icons, grid, wallpaper behind) | `asher_home.c` |
| Music lists (Artists, Albums, Search, Playlists...) | `asher_music.c` |
| Now Playing | `asher_nowplaying.c` |
| Lyrics screen | `asher_lyrics.c` |
| Stats screen | `asher_stats.c` |
| Settings additions, version screen | `asher_settings.c` |
| Looks (themes) and the wallpaper list | `asher_theme.c` |
| Colours, fonts, drawing helpers used everywhere | `asher_ui.c` / `asher_ui.h` |

## Every file in `source/apps/asher/`

| File | What it does |
|---|---|
| `asher_ui.c/.h` | Shared drawing layer: off-screen buffer, text, rounded boxes, sprites (`.asi`), loading animations (`.awp`), top bar, per-look fonts (`font_file[][]`). Version numbers live in `asher_ui.h`. |
| `asher_home.c` | Home screen. Each look has its own layout: a 2x2 grid of round icons, a Modern phone-style dock, a list for Original/Dark. |
| `asher_music.c` | The Music section. Builds a compact index of the music database in RAM so browsing and search are instant. Queue, shuffle modes, playlists, "remove from playlist". |
| `asher_nowplaying.c` | Now Playing: blurred-artwork background, art, title/artist/album, controls, progress, lyrics/shuffle/repeat/queue icons. Hold Select opens lyrics. |
| `asher_lyrics.c` | Reads `<song>.lrc`, wraps lines, scrolls with the song. `[instrumental]` shows the no-words screen, `[re:auto]` marks lyrics written by listening. |
| `asher_media.c` | Play/pause/skip/seek/volume shared by several screens. |
| `asher_quick.c` | "Hold Menu" extras: quick music controls panel and the queue. |
| `asher_stats.c` | Stats screen: artwork, live wallpaper, what's playing, moon phase, storage. Window positions must match `stats_bg` in `make_assets.py`. |
| `asher_theme.c` | The 5 looks (`theme_file[]`, `theme_name[]`), the wallpaper list `wps[]`, saving the choice to `/.rockbox/asher/state.txt`. |
| `asher_wallpaper.c/.h` | Plays `.awp` live wallpapers; picks the time-of-day scene (`asher_scene_for_time`). |
| `asher_list.c` | The list screen used inside Music and Settings: selection bar, clock, fast scrolling with a letter bubble. |
| `asher_font3d.c` | The 3D lettering (`.atf`) and the pop-up messages. |
| `asher_boot.c` | Boot gate: logo stays until the wheel is turned once round. |
| `asher_power.c` | Power-down countdown and the low-battery screen. |
| `asher_usb.c` | "Connected to a computer" screens, one per look, all drawn by code. |
| `asher_alert.c` | Low-battery buzz and chime. |
| `asher_settings.c` | Extra settings (click sound, etc.) and the "Asher OS Version" screen. |
| `asher_prefs.c` | Small key=value preferences in `/.rockbox/asher/prefs.txt`. |
| `asher_model.c` | Works out the exact iPod model and capacity. |
| `asher_tz.c` | Quick time-zone switch that keeps the clock right. |
| `asher_mem.c` | Memory set aside at start so opening screens never pauses music. |
| `moonphase.c`, `moontab.inc` | Moon phase from the date. |
| `asher_check.h` | Helper for menu items with a checkmark. |

## Files on the iPod the code reads and writes

| Path | Who | What |
|---|---|---|
| `/.rockbox/asher/ui/*` | read | Icons, loaders, 3D lettering (from `make_assets.py`) |
| `/.rockbox/asher/wallpaper/*.awp` | read | Wallpapers |
| `/.rockbox/asher/themes/*.cfg` | read | Each look's Rockbox settings |
| `/.rockbox/asher/state.txt` | write | Current look and wallpaper |
| `/.rockbox/asher/prefs.txt` | write | Asher OS preferences |
| `/.rockbox/asher/library.idx` | write | Cached music index |
| `/.rockbox/asher/update_library` | read, delete | Left by the PC sync script: rebuild the library at start |
| `<song>.lrc` | read | Lyrics |

## Rockbox files with Asher OS hooks

Search for `asher` in these to find the changes.

- `apps/root_menu.c`, `apps/main.c`, `apps/menu.c`, `apps/menus/main_menu.c`: start in Asher OS screens instead of Rockbox's.
- `apps/gui/list.c`, `apps/gui/bitmap/list.c`, `apps/gui/splash.c`, `apps/gui/viewport.c`, `apps/gui/option_select.c`, `apps/gui/skin_engine/*`: Asher OS look inside Rockbox's own menus.
- `apps/gui/usb_screen.c`, `firmware/usb.c`, `firmware/usbstack/*`: USB screens and faster connect.
- `apps/playback.c`, `apps/playlist.c`, `apps/tagcache.c`: queue, shuffle modes, library updates.
- `apps/menus/eq_menu.c`, `apps/menus/sound_menu.c`, `apps/menus/time_menu.c`: EQ presets, sound and clock settings.
- `firmware/backlight.c`, `firmware/powermgmt.c`, `firmware/target/arm/...`: backlight fades, battery, click wheel, screen and piezo tweaks per iPod.
- `apps/SOURCES`: the list of Asher OS `.c` files that get compiled. Add new files here.
- `apps/bitmaps/native/`: boot logo, power-down and USB pictures.

## Adding a new screen

1. Make `asher_myscreen.c` + `.h` in `source/apps/asher/`, with a function like `int asher_myscreen(void)`.
2. Add `asher/asher_myscreen.c` to `source/apps/SOURCES` next to the others.
3. Draw with the `aui_*` helpers from `asher_ui.h`; read buttons with `get_action()` like `asher_stats.c` does.
4. Call it from a menu (`asher_home.c` or `asher_settings.c`).
5. `./build.sh sim` and try it.
