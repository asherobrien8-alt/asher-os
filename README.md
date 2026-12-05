# Asher OS

Asher OS is free, open-source firmware for the iPod Classic, iPod Video and
iPod nano 3rd gen. It is built on [Rockbox](https://www.rockbox.org) and adds
its own home screen, music library, Now Playing screen, timed lyrics, themes,
live wallpapers, stats, loading animations and power-down and USB screens.
It dual boots with Apple's own software, so the iPod can always go back.

This copy is a **blank starter**. Every menu and feature works, but the look is
plain: black backgrounds, simple white icons, basic spinners. All the pictures
are drawn by one script (`assets/make_assets.py`), so there is no outside
artwork to worry about. Use it as it is, or make it yours.

## What's in it

| Feature | What it does |
|---|---|
| Home screen | Music, Now Playing, Settings, Stats, with a live wallpaper behind |
| Music | Artists, albums, songs, playlists, search, queue, shuffle |
| Now Playing | Big artwork, title/artist/album, progress bar, shuffle/repeat/queue icons |
| Lyrics | Hold **Select** in Now Playing. Timed lyrics light up line by line; songs with no words say so |
| 5 looks | Retro, Original, Dark, Modern, MoonPod: each with its own fonts, colours and icons |
| Live wallpapers | Animated backgrounds, one changes with the time of day |
| Stats | Album art, the live wallpaper, what's playing and tonight's moon phase |
| Boot / power / USB | Boot logo, a power-down countdown you can cancel, USB "Connected" screens |

## Get it on your iPod (no coding)

1. Download the zip for your iPod from the **Releases** page.
2. Install the Rockbox bootloader on the iPod once (see [docs/INSTALL.md](docs/INSTALL.md)).
3. Plug the iPod in, unzip the zip onto the root of the iPod drive, eject.

Full steps: [docs/INSTALL.md](docs/INSTALL.md).

## Change it

| I want to... | Read |
|---|---|
| Build it myself | [docs/BUILD.md](docs/BUILD.md) |
| Change icons, colours, wallpapers, fonts | [docs/CUSTOMIZE.md](docs/CUSTOMIZE.md) |
| Know which file does what | [docs/CODE_TOUR.md](docs/CODE_TOUR.md) |
| Get lyrics and sync music from a Windows PC | [pc-tools/README.md](pc-tools/README.md) |
| Change it with Claude or another AI | [AGENTS.md](AGENTS.md) |

## Folders

```
source/      the whole firmware source (Rockbox + Asher OS in source/apps/asher/)
assets/      the script that draws every picture, plus fonts, themes and skins
pc-tools/    optional Windows scripts: copy music to the iPod, fetch lyrics
docs/        install, build, customise, code tour
build.sh     one command to build everything
```

## License

GPL v2 or later, same as Rockbox ([LICENSE](LICENSE)). Fonts are under the SIL
Open Font License; their license files sit next to them in `assets/fonts/`.
Asher OS is not made by or connected to Apple. iPod is a trademark of Apple Inc.
