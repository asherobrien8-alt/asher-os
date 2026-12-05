# PC tools (Windows, optional)

Python scripts that keep a music library on your PC and copy it to the iPod,
with lyrics. You don't need them: dragging songs into the iPod's `Music`
folder works too.

## Setup (once)

1. Install Python 3 from <https://www.python.org> (tick "Add to PATH").
2. Put your songs in `C:\Users\<you>\Music\Library\Artist\Album\`.
3. Optional playlists: `.m3u8` files in `C:\Users\<you>\Music\iPod Playlists\`.
4. Copy this `pc-tools` folder anywhere (the scripts always look in your
   Music folder).

## Use

Plug in the iPod (with Asher OS installed), then double-click:

| File | What it does |
|---|---|
| `1 Sync iPod.bat` | Copies the whole Library and playlists to the iPod. Songs found only on the iPod are copied back to the PC first, and playlist changes made on the iPod are kept. |
| `2 Get Lyrics and Sync.bat` | Saves `<song>.lrc` next to every song from LRCLIB (free), or from lyrics inside the file, then syncs. |
| `3 More Lyrics and Sync.bat` | For songs still without timed lyrics: asks Musixmatch, NetEase, Megalobiz and Genius, then listens to the song with Whisper (runs on your PC, no account): times untimed lyrics, marks songs with no singing as instrumental, and writes lyrics by ear for the rest. Can take hours. |

Each script can also run by hand; `py script.py --test` runs its self-check,
and `sync_ipod.py` without `--apply` only previews.

## Lyrics file format

```
[00:12.40]First line
[00:15.90]Second line
```

`[instrumental]` alone = "This song has no words". `[re:auto]` = written by
listening (the lyrics screen shows "auto lyrics"). Lines without times are
shown all at once.

Lyrics belong to their songwriters. These tools fetch them for your own
listening; don't publish the `.lrc` files.
