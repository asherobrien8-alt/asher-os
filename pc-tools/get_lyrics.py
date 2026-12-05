"""Get Lyrics for Asher OS 2.9.

For every song in Music\\Library that has no lyrics yet, this saves
"<song>.lrc" right next to it. sync_ipod.py then carries those files to the
iPod, where Now Playing > hold Select shows them.

Where the lyrics come from, in order:
  1. LRCLIB (lrclib.net, free, no account): timed lyrics if it has them,
     plain lyrics if not.
  2. Lyrics already inside the song file (many downloads have them).

Songs it couldn't find are remembered in lyrics_missing.json so the next run
doesn't ask again (run with --retry to ask again anyway).

  py get_lyrics.py           -> fetch
  py get_lyrics.py --retry   -> also re-try songs that had none last time
  py get_lyrics.py --test    -> self-check, no network
"""
import json, re, sys, time, pathlib, threading, urllib.parse, urllib.request
from concurrent.futures import ThreadPoolExecutor

HOME = pathlib.Path.home()
MUSIC = HOME / "Music"
LIBRARY = MUSIC / "Library"
MISSING = MUSIC / "lyrics_missing.json"
REPORT = MUSIC / "lyrics_report.txt"
AUDIO = {".mp3", ".flac", ".m4a", ".aac", ".ogg", ".opus", ".wav", ".wma", ".aiff", ".aif", ".ape", ".wv"}
API = "https://lrclib.net/api/"
UA = {"User-Agent": "AsherOS-GetLyrics/1.0 (personal iPod lyrics sync)"}


def clean_title(t):
    """'Song (feat. X) [Remastered 2011] - Live' -> 'Song'"""
    t = re.sub(r"\s*[\(\[][^)\]]*(feat|ft\.|with |remaster|version|edit|live|mix|explicit|clean|prod)[^)\]]*[\)\]]", "", t, flags=re.I)
    t = re.sub(r"\s+-\s+(.*remaster.*|live.*|single version|radio edit)$", "", t, flags=re.I)
    return t.strip()


def main_artist(a):
    return re.split(r"\s*(?:,|;|/|&| feat\.? | ft\.? | x | with )\s*", a, flags=re.I)[0].strip() if a else a


def tags(path):
    """artist, title, album, seconds (best effort)"""
    import mutagen
    try:
        f = mutagen.File(path, easy=True)
    except Exception:
        f = None
    def g(k):
        try:
            v = f.get(k) if f and f.tags else None
            return v[0] if v else ""
        except Exception:
            return ""
    artist, title, album = g("artist") or g("albumartist"), g("title"), g("album")
    if not title:                                   # "01 - Song.mp3" -> "Song"
        title = re.sub(r"^\d+\s*[-.]\s*", "", path.stem)
    if not artist:                                  # Library/<artist>/<album>/song
        artist = path.parent.parent.name if path.parent.parent != LIBRARY.parent else ""
    secs = int(round(f.info.length)) if f and getattr(f, "info", None) and f.info.length else 0
    return artist, title, album, secs


def embedded(path):
    """lyrics stored inside the file, or ''"""
    try:
        import mutagen
        f = mutagen.File(path)
        if f is None or f.tags is None:
            return ""
        t = f.tags
        for k in list(t.keys()):
            ks = str(k).upper()
            if ks.startswith("USLT") or ks in ("\xa9LYR", "LYRICS", "UNSYNCEDLYRICS", "LYRICS-ENG"):
                v = t[k]
                v = getattr(v, "text", v)
                if isinstance(v, list):
                    v = "\n".join(str(x) for x in v)
                if str(v).strip():
                    return str(v).strip()
    except Exception:
        pass
    return ""


def get_json(url):
    for attempt in range(3):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=20) as r:
                return json.loads(r.read().decode("utf-8"))
        except urllib.error.HTTPError as e:
            if e.code == 404:
                return None
            time.sleep(2 * (attempt + 1))
        except Exception:
            time.sleep(2 * (attempt + 1))
    return None


def best_text(hit):
    if not hit or hit.get("instrumental"):
        return "", ""
    if hit.get("syncedLyrics"):
        return hit["syncedLyrics"], "timed"
    if hit.get("plainLyrics"):
        return hit["plainLyrics"], "plain"
    return "", ""


def lrclib(artist, title, album, secs):
    q = {"artist_name": artist, "track_name": title}
    if album:
        q["album_name"] = album
    if secs:
        q["duration"] = secs
    text, kind = best_text(get_json(API + "get?" + urllib.parse.urlencode(q)))
    if text:
        return text, kind
    # search: cleaned title and main artist, closest length, timed first
    tries = [(clean_title(title), artist), (clean_title(title), main_artist(artist)), (clean_title(title), "")]
    for t, a in dict.fromkeys(tries):            # full artist first ("Tyler, The Creator")
        q = {"track_name": t}
        if a:
            q["artist_name"] = a
        hits = get_json(API + "search?" + urllib.parse.urlencode(q)) or []
        hits = [h for h in hits if not h.get("instrumental") and (h.get("syncedLyrics") or h.get("plainLyrics"))]
        if secs:
            hits = [h for h in hits if abs((h.get("duration") or secs) - secs) <= 4]
        if not a:                                    # title-only search: artist must still match
            ma = main_artist(artist).lower()
            hits = [h for h in hits if ma and ma in (h.get("artistName") or "").lower()]
        hits.sort(key=lambda h: (not h.get("syncedLyrics"), abs((h.get("duration") or secs) - secs)))
        if hits:
            return best_text(hits[0])
    return "", ""


def lrc_of(p):
    return p.with_suffix(".lrc")


def run(retry):
    songs = sorted(f for f in LIBRARY.rglob("*") if f.is_file() and f.suffix.lower() in AUDIO)
    missing = set()
    if MISSING.exists() and not retry:
        try:
            missing = set(json.loads(MISSING.read_text(encoding="utf-8")))
        except Exception:
            missing = set()
    todo = [s for s in songs if not lrc_of(s).exists() and str(s.relative_to(LIBRARY)) not in missing]
    have = sum(1 for s in songs if lrc_of(s).exists())
    print(f"Songs: {len(songs)}   already have lyrics: {have}   to look up: {len(todo)}", flush=True)
    counts = {"timed": 0, "plain": 0, "in file": 0, "none": 0}
    none_list, lock = [], threading.Lock()

    def one(i_song):
        i, s = i_song
        artist, title, album, secs = tags(s)
        text, kind = lrclib(artist, title, album, secs) if artist and title else ("", "")
        if not text:
            text, kind = embedded(s), "in file"
        with lock:
            if text:
                lrc_of(s).write_text(text.strip() + "\n", encoding="utf-8")
                counts[kind] += 1
            else:
                counts["none"] += 1
                none_list.append(str(s.relative_to(LIBRARY)))
            if (i + 1) % 25 == 0:
                print(f"  {i + 1}/{len(todo)} looked up", flush=True)

    with ThreadPoolExecutor(max_workers=6) as ex:
        list(ex.map(one, enumerate(todo)))
    missing.update(none_list)
    MISSING.write_text(json.dumps(sorted(missing), indent=0), encoding="utf-8")
    lines = [f"Lyrics found: {counts['timed']} timed, {counts['plain']} plain, {counts['in file']} from the song file",
             f"No lyrics anywhere: {counts['none']}", ""]
    lines += ["  " + n for n in sorted(none_list)]
    REPORT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("\n".join(lines[:2]))


def self_test():
    assert clean_title("Song (feat. X) [Remastered 2011]") == "Song"
    assert clean_title("Song - Live at Wembley") == "Song"
    assert clean_title("Normal Song") == "Normal Song"
    assert main_artist("Artist One, Artist Two") == "Artist One"
    assert main_artist("A & B") == "A"
    assert best_text({"syncedLyrics": "[00:01.00]x", "plainLyrics": "x"}) == ("[00:01.00]x", "timed")
    assert best_text({"plainLyrics": "x"}) == ("x", "plain")
    assert best_text({"instrumental": True}) == ("", "")
    assert lrc_of(pathlib.Path("a/01 - Song.flac")).name == "01 - Song.lrc"
    print("self-test ok")


if __name__ == "__main__":
    if "--test" in sys.argv:
        self_test()
    else:
        run("--retry" in sys.argv)
