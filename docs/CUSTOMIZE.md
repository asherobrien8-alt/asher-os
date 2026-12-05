# Making Asher OS yours

Almost everything you see is either a picture made by
`assets/make_assets.py`, or a colour in a small text file. You can change most
of the look without touching the C code.

After any change: `./build.sh assets`, then copy `build/assets/.rockbox` onto
the iPod (or `./build.sh classic` etc. for a full zip).

## Where each picture lives on the iPod

All under `/.rockbox/`:

| Path | What | Size (px) |
|---|---|---|
| `asher/ui/music.asi`, `play`, `settings`, `stats` (+ `_s` = selected) | Home icons, Retro look | 66 (80 selected) |
| `asher/ui/m_*.asi` | Home icons, Modern look | 78 (92) |
| `asher/ui/md_*.asi` | Home icons, Dark look | 54 (62) |
| `asher/ui/p_*.asi` | Home icons, MoonPod look | 66 (80) |
| `asher/ui/lbl_*.asi` | Labels under the home icons | height 17 |
| `asher/ui/bar_*.asi` | Top bar backgrounds | 320x30 |
| `asher/ui/note.asi` | Picture when a song has no artwork | 70x70 |
| `asher/ui/moon0-7.asi` | Moon phases (Stats, MoonPod) | 34x34 |
| `asher/ui/mp_logo.asi`, `mp_mascot.asi` | MoonPod top bar | 123x28, 44x40 |
| `asher/ui/m_np_*.asi` | Small play/skip buttons | 14 / 30 |
| `asher/ui/stats_bg.asi`, `m_npbg.asi` | Full-screen backgrounds | 320x240 |
| `asher/ui/ldr_*.awp`, `m_ldr.awp` | Loading animations | see make_assets.py |
| `asher/ui/m_usb.awp`, `m_usbtxt.awp` | Modern USB screen | 100x132, 260x36 |
| `asher/ui/f3d_*.atf` | 3D lettering (pop-ups, Retro titles) | height 26 / 16 / 12 |
| `asher/wallpaper/<name>.awp` | Live wallpapers (`_p` and `_s` are smaller copies) | 320x240 |
| `asher/themes/*.cfg` | Each look's colours and font | text |
| `wps/asher_*.sbs` + folders | Top status bar layout (Rockbox skin language) | text + bmp |
| `fonts/*.fnt` | Fonts | |

Keep each picture the same size as the one it replaces unless you also change
the code that places it.

### Pictures inside the firmware

The boot logo, power-down screen and USB screens are compiled into the
firmware, from `source/apps/bitmaps/native/`:

| File | What |
|---|---|
| `rockboxlogo.320x98x16.bmp` | Boot logo (really full screen, 320x240) |
| `rockboxlogo.220x68x16.bmp` | Small logo |
| `pdsky.320x240x16.bmp` | Power-down background |
| `pdsun.94x94x16.bmp` | The circle that sinks while powering down |
| `pddigits.380x104x16.bmp` | Countdown digits 5 4 3 2 1 (76 px each) |
| `usbbg`, `usbok` (320x240), `usbstick` (176x116) | USB screens |

Pure magenta `#FF00FF` means see-through. Redraw them with
`python3 assets/make_assets.py --builtin --no-fonts`, or paint your own BMPs
at the same size, then rebuild the firmware.

## File formats

All little-endian. Colours are RGB565.

- **ASI** (still picture): `"ASI1"`, u16 width, u16 height, width*height
  RGB565 pixels, then width*height alpha bytes (0 = see-through).
- **AWP** (animation / wallpaper): `"AWP1"`, u16 width, u16 height,
  u16 frame count, u16 milliseconds per frame, then the RGB565 frames.
- **ATF** (3D lettering): `"ATF1"`, u8 height, u8 first char, u8 count, u8 0;
  per letter u16 x, u8 width, u8 advance; u16 atlas width; then three
  atlas*height planes: outline, 3D side, face.

`save_asi`, `save_awp` and `make_atf` in `make_assets.py` write them.

## Common changes

**Change the icons.** Edit `glyph()` (the shapes) or `icon()` (the tile
behind) in `make_assets.py`. Or draw your own PNGs and save them with
`save_asi(Image.open("my.png"), path)`.

**Add a wallpaper.**
1. Add a `kind` to `wall_frames()` and its name to `WALLPAPERS`, or turn a
   video into one: `python3 source/tools/asher/video_to_awp.py clip.mp4 name`
   (needs ffmpeg). You need `name.awp`, `name_p.awp` (224x168) and
   `name_s.awp` (160x120).
2. Add a line to `wps[]` in `source/apps/asher/asher_theme.c`:
   `{ "Shown Name", "name", false, WT_OLD },`
   (`WT_OLD` = Retro/Original/Dark/MoonPod, `WT_MODERN` = Modern/Dark,
   `WT_MOON` = Dark/MoonPod). Keep `FIRST_MODERN_WP` pointing at the first
   `WT_MODERN` entry.
3. Rebuild the firmware.

**Change a look's colours.** Edit `assets/themes/<look>.cfg` (Rockbox
settings: list colours, selector, font). Colours drawn by the code itself are
in `source/apps/asher/asher_ui.c` (search for the look's name).

**Change fonts.** Drop a `.ttf` (with a license that lets you share it) into
`assets/fonts/`, then point an entry in `FONT_LIST` at it. Keep the output
names the same, or change `font_file[][]` in `asher_ui.c`.

**Change the boot logo.** Edit `builtin()` in `make_assets.py` (or replace the
BMP), run with `--builtin`, rebuild.

**Rename it.** The name on screen comes from the boot logo picture and
`ASHER_OS_VERSION` / the version screen in `source/apps/asher/asher_settings.c`.
