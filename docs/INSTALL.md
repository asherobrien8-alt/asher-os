# Installing Asher OS

Asher OS runs on top of the Rockbox bootloader. Apple's software stays on the
iPod, so you can always go back to it.

## Which zip?

| Your iPod | Zip |
|---|---|
| iPod Classic (6th / 7th gen, 80/120/160 GB) | `AsherOS_<version>_classic.zip` |
| iPod Video 5th gen (2005, 30/60 GB) | `AsherOS_<version>_video.zip` |
| iPod Video 5.5th gen (late 2006, 30/80 GB, brighter screen) | `AsherOS_<version>_video55.zip` |
| iPod nano 3rd gen (the short, wide one) | `AsherOS_<version>_nano3g.zip` |

Not sure between 5th and 5.5th gen? Either zip works; the 5.5 one only adds
small fixes for that model.

## Steps

1. **Install the Rockbox bootloader once.** Download Rockbox Utility from
   <https://www.rockbox.org/download/>, plug in the iPod, and let it install
   the bootloader for your model. (Your model must be listed there. The
   Rockbox manual for your model also says which button starts Apple's
   software instead.)
2. **Download the Asher OS zip** for your iPod from this repo's Releases page.
3. **Unzip it onto the iPod.** Copy the `.rockbox` folder from the zip to the
   top level of the iPod drive and replace everything. On Windows turn on
   *View > Show > Hidden items* first, since `.rockbox` is a hidden folder.
4. **Eject the iPod** properly, unplug it, and it starts Asher OS.
5. **Add music.** Copy songs into a `Music` folder on the iPod (or use
   `pc-tools`, see [../pc-tools/README.md](../pc-tools/README.md)). Asher OS
   builds its library by itself the next time it starts.

## Lyrics

Put a `.lrc` file next to each song with the same name (`Song.mp3` and
`Song.lrc`). In Now Playing, hold **Select** to see them.

- Timed lines (`[01:23.45] words`) light up as the song plays.
- Lines with no times are shown all at once.
- A file with just `[instrumental]` shows "This song has no words".

`pc-tools/get_lyrics.py` and `more_lyrics.py` fetch these for a whole library.

## Updating

Copy the `.rockbox` folder from a newer zip over the old one. Settings,
playlists and play counts are kept.

## Going back

Use Rockbox Utility's *Uninstall* to remove the bootloader, or restore the
iPod in iTunes / Finder.
