"""
sync_ipod.py - put your whole Library on the iPod, safely.

  1. Playlists: your PC playlists ("iPod Playlists") and the ones on the iPod
     are MERGED - songs you added on the iPod, and playlists you made on the
     iPod, are kept. Songs that moved in Library
     are found again. The merged playlists are saved on both the PC and iPod.
  2. Any song that's on the iPod but not in your Library is copied into
     Library first, so nothing is lost.
  3. "iPod Music" on the PC is rebuilt with EVERY song in Library (one copy of
     each, plus their covers) and copied to the iPod's Music folder, so they all
     show up in All Songs, Albums, Artists and Search. Playlists stay as they are.
     (Add --playlists-only to go back to only the songs your playlists use.)
  4. The iPod updates its library by itself the next time it starts.

Plug the iPod in first.
Preview (changes nothing):  py -X utf8 sync_ipod.py
Do it:                      py -X utf8 sync_ipod.py --apply
"""
import os, re, sys, shutil, string, pathlib, subprocess, unicodedata

try:
    import mutagen
except ImportError:
    sys.exit("Needs mutagen:  py -m pip install mutagen")

HOME = pathlib.Path.home()
MUSIC = HOME / "Music"
LIBRARY = MUSIC / "Library"
PCPL = MUSIC / "iPod Playlists"
OUT = MUSIC / "iPod Music"
APPLY = "--apply" in sys.argv
AUDIO = {".mp3", ".flac", ".m4a", ".aac", ".ogg", ".opus", ".wav", ".wma", ".aiff", ".aif", ".ape", ".wv"}
IMAGES = {".jpg", ".jpeg", ".png", ".lrc"}   # 2.9: lyrics travel with the songs like covers do

def norm(s):
    s = unicodedata.normalize("NFKD", s or "").encode("ascii", "ignore").decode().replace("$", "s")
    return re.sub(r"[^a-z0-9]", "", s.lower())

def stem_key(p):
    return norm(re.sub(r"^\s*\d{1,2}(-\d{1,2})?\s*-\s*", "", pathlib.PurePath(p).stem))

def length(p):
    try:
        return float(mutagen.File(p).info.length or 0)
    except Exception:
        return 0.0

# ---------------------------------------------------------------- find the iPod
def find_ipod():
    for letter in string.ascii_uppercase[3:]:
        root = pathlib.Path(f"{letter}:\\")
        try:
            if (root / ".rockbox" / "asher").is_dir():   # an iPod with Asher OS on it
                return root
        except OSError:
            pass
    return None

IPOD = pathlib.Path(sys.argv[sys.argv.index("--ipod") + 1]) if "--ipod" in sys.argv else find_ipod()
if not IPOD:
    sys.exit("Can't find the iPod - plug it in (it needs Asher OS installed), or pass --ipod E:\\.")
IMUSIC, IPL = IPOD / "Music", IPOD / "Playlists"
print("MODE:", "APPLY" if APPLY else "PREVIEW (nothing is changed)")
print("iPod:", IPOD)

# ---------------------------------------------------------------- Library index
print("Reading Library...")
lib_files = [f for f in LIBRARY.rglob("*") if f.is_file() and f.suffix.lower() in AUDIO]
by_stem, future = {}, set()          # future: songs that get copied into Library
for f in lib_files:
    by_stem.setdefault(stem_key(f), []).append(f)

def resolve(line, base_music):
    """a playlist line -> the song's file in Library (or None)"""
    line = line.strip().replace("\\", "/")
    if not line.startswith("../Music/"):
        return None
    rel = pathlib.PurePosixPath(line[len("../Music/"):])
    p = LIBRARY / rel
    if p.exists() or p in future:
        return p
    # it moved in Library: same song name, and the same length if we can tell
    cands = by_stem.get(stem_key(rel.name), [])
    if len(cands) == 1:
        return cands[0]
    old = base_music / rel if base_music else None
    if cands and old and old.exists():
        L = length(old)
        close = [c for c in cands if abs(length(c) - L) <= 3]
        if len(close) == 1:
            return close[0]
    return None

# ---------------------------------------------------------------- 2. rescue songs only on the iPod
print("Checking the iPod for songs that aren't in Library...")
lib_lens = {}
rescue = []
for f in IMUSIC.rglob("*"):
    if not f.is_file() or f.suffix.lower() not in AUDIO:
        continue
    rel = f.relative_to(IMUSIC)
    if (LIBRARY / rel).exists():
        continue
    if by_stem.get(stem_key(f)):
        continue        # Library has a song by that name (moved, or the version you picked)
    rescue.append(f)
for f in rescue:
    future.add(LIBRARY / f.relative_to(IMUSIC))
print(f"\n== Songs only on the iPod (copied into Library): {len(rescue)}")
for f in rescue:
    print("   ", f.relative_to(IMUSIC))
if APPLY:
    for f in rescue:
        dest = LIBRARY / f.relative_to(IMUSIC)
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(f, dest)
        lib_files.append(dest)
        by_stem.setdefault(stem_key(dest), []).append(dest)

# ---------------------------------------------------------------- 1. merge playlists
def read_pl(p):
    try:
        return [l for l in p.read_text(encoding="utf-8-sig", errors="ignore").splitlines()
                if l.strip() and not l.startswith("#")]
    except OSError:
        return []

names = {}
for folder in (PCPL, IPL):
    if folder.is_dir():
        for p in folder.glob("*.m3u*"):
            if "random" in p.stem.lower():
                continue
            names.setdefault(p.stem.lower(), p.name)
# songs taken out of playlists on the iPod (Asher OS 2.6.0 writes them down)
RLOG = IPOD / ".rockbox" / "asher" / "removed.txt"
removed = {}
if RLOG.exists():
    for row in RLOG.read_text(encoding="utf-8", errors="ignore").splitlines():
        if "\t" in row:
            plf, song = row.split("\t", 1)
            if song.startswith("/Music/"):
                removed.setdefault(plf.lower(), set()).add(LIBRARY / pathlib.PurePosixPath(song[len("/Music/"):]))
    n = sum(len(v) for v in removed.values())
    print(f"\n== Songs you took out of playlists on the iPod: {n} (they stay out)")
merged, needed, dropped, extra_total = {}, set(), [], 0
print(f"\n== Playlists ({len(names)}):")
for key, fname in sorted(names.items()):
    pc_lines, ip_lines = read_pl(PCPL / fname), read_pl(IPL / fname)
    # Vacant Songs is kept by the iPod: gone there (empty) = gone
    if key.startswith("vacant songs") and not (IPL / fname).exists():
        if APPLY and (PCPL / fname).exists():
            (PCPL / fname).unlink()
        continue
    ip_now = {resolve(l, IMUSIC) for l in ip_lines}
    gone = removed.get(fname.lower(), set()) - ip_now      # added back since? then it stays
    out, seen, extra = [], set(), 0
    for src_lines, base, from_ipod in ((pc_lines, None, False), (ip_lines, IMUSIC, True)):
        for line in src_lines:
            p = resolve(line, base)
            if p and p in gone:
                continue                            # you took it out on the iPod
            if not p:
                if not from_ipod or line not in pc_lines:
                    dropped.append(f"{pathlib.Path(fname).stem}: {line}")
                continue
            l2 = "../Music/" + p.relative_to(LIBRARY).as_posix()
            if l2 in seen:
                continue
            seen.add(l2)
            out.append(l2)
            needed.add(p)
            if from_ipod:
                extra += 1
    merged[fname] = out
    extra_total += extra
    where = "PC + iPod" if pc_lines and ip_lines else ("iPod only (made on the iPod)" if ip_lines else "PC only")
    print(f"   {pathlib.Path(fname).stem}: {len(out)} songs  ({where}"
          + (f", {extra} added on the iPod" if extra else "") + ")")
if dropped:
    print(f"\n== Playlist lines whose song can't be found anywhere (left out): {len(dropped)}")
    for d in dropped[:60]:
        print("   ", d)

# ---------------------------------------------------------------- 3. iPod Music on the PC
print(f"\nSongs your playlists use: {len(needed)}")
if "--playlists-only" not in sys.argv:
    needed.update(f for f in lib_files if f.suffix.lower() in AUDIO)
    print(f"Songs going on the iPod (your whole Library): {len(needed)}")
linked = copied = removed = relinked = 0
if APPLY:
    PCPL.mkdir(exist_ok=True)
    IPL.mkdir(exist_ok=True)
    for fname, lines in merged.items():
        text = "#EXTM3U\n" + "".join(l + "\n" for l in lines)
        (PCPL / fname).write_text(text, encoding="utf-8", newline="\n")
        (IPL / fname).write_text(text, encoding="utf-8", newline="\n")
    folders = set()
    for src in sorted(needed):
        dst = OUT / src.relative_to(LIBRARY)
        folders.add((src.parent, dst.parent))
        if dst.exists():
            try:
                if os.path.samefile(src, dst):
                    continue
            except OSError:
                pass
            dst.unlink()                         # an old copy: the Library one changed
            relinked += 1
        dst.parent.mkdir(parents=True, exist_ok=True)
        try:
            os.link(src, dst); linked += 1
        except OSError:
            shutil.copy2(src, dst); copied += 1
    for sdir, ddir in folders:
        for img in sdir.iterdir():
            if img.suffix.lower() in IMAGES:
                d = ddir / img.name
                if d.exists():
                    d.unlink()
                try:
                    os.link(img, d)
                except OSError:
                    shutil.copy2(img, d)
    keep = {OUT / p.relative_to(LIBRARY) for p in needed}
    for p in list(OUT.rglob("*")):
        if p.is_file() and p.suffix.lower() not in IMAGES and p not in keep:
            p.unlink(); removed += 1
    for p in sorted((x for x in OUT.rglob("*") if x.is_dir()), key=lambda x: -len(x.parts)):
        if not any(q.suffix.lower() not in IMAGES for q in p.rglob("*") if q.is_file()):
            shutil.rmtree(p, ignore_errors=True)
    print(f"iPod Music: {linked} linked, {copied} copied, {relinked} refreshed, {removed} removed")

# ---------------------------------------------------------------- copy to the iPod
# compares every file itself (size and date), so the counts are exact
def differs(a, b):
    try:
        sa, sb = a.stat(), b.stat()
    except OSError:
        return True
    return sa.st_size != sb.st_size or sa.st_mtime > sb.st_mtime + 2

src_files = {f.relative_to(OUT): f for f in OUT.rglob("*") if f.is_file()} if OUT.is_dir() else {}
to_copy = [r for r, f in src_files.items() if differs(f, IMUSIC / r)]
extra = [f for f in IMUSIC.rglob("*") if f.is_file() and f.relative_to(IMUSIC) not in src_files]
songs_copy = sum(1 for r in to_copy if r.suffix.lower() in AUDIO)
if not APPLY:
    print(f"\nOn the iPod (as things are now): {songs_copy} songs to copy (+{len(to_copy) - songs_copy} covers/lyrics),"
          f" {len(extra)} files to take off")
    print("\nPreview only. If it looks right:  py -X utf8 sync_ipod.py --apply")
else:
    need = sum(src_files[r].stat().st_size for r in to_copy)
    free = shutil.disk_usage(IPOD).free + sum(f.stat().st_size for f in extra)
    print(f"\nTo copy: {need / 1e9:.1f} GB, free on the iPod: {free / 1e9:.1f} GB")
    if need > free - 200e6:
        sys.exit("Not enough room on the iPod - nothing was copied.")
    print(f"\nCopying {len(to_copy)} files to the iPod (this takes a while)...")
    failed = []
    for k, r in enumerate(sorted(to_copy)):
        d = IMUSIC / r
        try:
            d.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src_files[r], d)
        except OSError as ex:
            failed.append(f"{r}: {ex}")
        if k % 50 == 49:
            print(f"   {k + 1} / {len(to_copy)}")
    for f in extra:
        try:
            f.unlink()
        except OSError as ex:
            failed.append(f"{f}: {ex}")
    for d in sorted((x for x in IMUSIC.rglob("*") if x.is_dir()), key=lambda x: -len(x.parts)):
        try:
            if not any(d.iterdir()):
                d.rmdir()
        except OSError:
            pass
    print(f"iPod: {songs_copy} songs copied (+{len(to_copy) - songs_copy} covers/lyrics), {len(extra)} files taken off")
    if failed:
        print(f"Couldn't copy {len(failed)} (run it again):")
        for x in failed[:20]:
            print("   ", x)
    else:
        if RLOG.exists():                       # those removals are on the PC now too
            done = RLOG.with_name("removed_synced.txt")
            with open(done, "a", encoding="utf-8") as fo:
                fo.write(RLOG.read_text(encoding="utf-8", errors="ignore"))
            RLOG.unlink()
        flag = IPOD / ".rockbox" / "asher" / "update_library"
        flag.parent.mkdir(parents=True, exist_ok=True)
        flag.write_text("synced\n")
        print("\nDone. Eject the iPod - Asher OS updates its library when it starts.")
