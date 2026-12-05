# Instructions for AI coding assistants (Claude, Codex, Copilot, Cursor...)

You are working on **Asher OS**, custom firmware for iPods built on Rockbox.
The person you're helping may be new to coding. Explain steps plainly, change
one thing at a time, and build/test after each change.

## Map

- `source/` = full Rockbox tree. Asher OS code: `source/apps/asher/`.
  Read `docs/CODE_TOUR.md` first: it says which file does what.
- `assets/make_assets.py` draws every picture the OS loads from disk
  (icons, loaders, wallpapers, skins, 3D lettering) and builds fonts.
  `--builtin` also redraws the pictures compiled into the firmware
  (`source/apps/bitmaps/native/`: boot logo, power-down, USB).
- `assets/themes/*.cfg` = per-look Rockbox settings. `assets/wps/*.sbs` = status bar skins.
- `build.sh` = the only build entry point. `docs/BUILD.md` explains it.
- `pc-tools/` = optional Windows Python scripts (music sync, lyrics).

## Build and test

```sh
./build.sh sim && cd build/sim && ./rockboxui    # desktop simulator, fastest check
./build.sh classic                                 # real firmware zip in dist/
```

iPod builds need the Rockbox ARM toolchain (`source/tools/rockboxdev.sh`,
see docs/BUILD.md). If it's missing, test in the simulator, or push and let
GitHub Actions build (`.github/workflows/build.yml`).

## Rules that keep it working

- Screen is 320x240, RGB565. The nano 3G build has less RAM: avoid big new buffers.
- Asset sizes and formats are fixed by the C code. If you change a picture's
  size, change the code that places it too. Formats are in docs/CUSTOMIZE.md.
- `stats_bg` window positions in `make_assets.py` must match `ART_X/ART_Y`
  etc. in `asher_stats.c`.
- `version.txt` written by `make_assets.py` must equal `ASHER_ASSETS_VERSION`
  in `asher_ui.h`, or the home screen says the pictures are out of date.
  Bump both together when the asset set changes in a way old firmware can't use.
- New `.c` files must be added to `source/apps/SOURCES`.
- Wallpapers: entries in `wps[]` (`asher_theme.c`) need `<name>.awp`,
  `<name>_p.awp`, `<name>_s.awp`. Keep `FIRST_MODERN_WP` correct.
- Don't put copyrighted art, logos, characters or fonts without a
  redistribution license into the repo. Draw it in `make_assets.py` or use
  openly licensed files and keep their license next to them.
- Don't reformat or rename Rockbox files you don't need to touch; keep diffs small.
- Bump `ASHER_OS_VERSION` in `asher_ui.h` for a release.

## Common requests and where to go

| Request | Where |
|---|---|
| "Make the icons look like X" | `glyph()` / `icon()` in `assets/make_assets.py`, or load PNGs and `save_asi()` them |
| "New theme colours" | `assets/themes/<look>.cfg`, plus colours in `asher_ui.c` |
| "Add a wallpaper" | `wall_frames()` + `WALLPAPERS` in make_assets.py, and `wps[]` in `asher_theme.c` |
| "Change the boot logo" | `builtin()` in make_assets.py, run with `--builtin` |
| "Change Now Playing layout" | `draw()` in `asher_nowplaying.c` |
| "Add a menu item" | `asher_settings.c` (settings) or `asher_home.c` (home) |
| "Lyrics look" | `asher_lyrics.c` |
