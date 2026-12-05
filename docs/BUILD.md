# Building Asher OS

You need Linux (or WSL on Windows, or a Mac with the Rockbox toolchain).
Easiest: let GitHub build it (bottom of this page).

## 1. Tools

Ubuntu / Debian / WSL:

```sh
sudo apt-get install build-essential git zip unzip texinfo bison flex \
  automake autoconf libtool libtool-bin libncurses-dev libmpfr-dev libmpc-dev \
  libgmp-dev zlib1g-dev libfreetype-dev pkg-config python3 python3-pil \
  python3-numpy libsdl2-dev
```

## 2. The ARM compiler (once, about 30-60 minutes)

```sh
cd source/tools
yes | RBDEV_PREFIX=$HOME/cross RBDEV_TARGET=a ./rockboxdev.sh
export PATH=$HOME/cross/bin:$PATH     # put this in ~/.bashrc too
```

## 3. Build

From the top of the repo:

```sh
./build.sh classic      # or: video, video55, nano3g, all
```

The finished zip is in `dist/`. Install it as in [INSTALL.md](INSTALL.md).

## The simulator (try it on your computer)

```sh
./build.sh sim
cd build/sim && ./rockboxui
```

Keys: Up/Down = turn the wheel, Enter = Select, Escape = Menu,
Space = Play/Pause, Right/Left = skip. Hold a key to "hold" a button.
The simulator's iPod drive is `build/sim/simdisk/`; put songs in
`simdisk/Music/`.

## What build.sh does

1. Compiles `convttf` (turns `.ttf` fonts into Rockbox `.fnt`).
2. Runs `assets/make_assets.py`: draws every icon, loader, wallpaper and skin
   picture into `build/assets/.rockbox/`, and builds the fonts.
3. Runs Rockbox's `configure` + `make` + `make zip` in `build/<target>/`.
4. Unzips `rockbox.zip`, lays `build/assets/.rockbox` on top, zips it again as
   `dist/AsherOS_<version>_<target>.zip`.

The version comes from `ASHER_OS_VERSION` in `source/apps/asher/asher_ui.h`.

## Targets

| build.sh name | Rockbox configure | Extra define |
|---|---|---|
| classic | `--target=ipod6g --type=n` | |
| video | `--target=ipodvideo --ram=64 --type=n` | `-DASHER_VIDEO_GEN=50` |
| video55 | `--target=ipodvideo --ram=64 --type=n` | `-DASHER_VIDEO_GEN=55` |
| nano3g | `--target=ipodnano3g --type=n` | |
| sim | `--target=ipod6g --type=s` | |

## Build on GitHub instead

Fork this repo, open the **Actions** tab, pick **Build Asher OS**, press
**Run workflow**. When it's done the zips are under the run's *Artifacts*.
Push a tag like `v1.0` and the zips are also attached to a Release.
The first run takes about an hour (it builds the compiler); later runs reuse it.
