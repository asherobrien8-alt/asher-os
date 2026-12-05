"""More Lyrics for Asher OS: the second pass after get_lyrics.py.

For every song in Music\\Library that has no lyrics, or only untimed lyrics:

 1. Asks more places: Musixmatch, NetEase, Megalobiz (timed) and Genius
    (words only), through the `syncedlyrics` package. Timed lyrics are only
    kept if their timing fits the song's length (so a wrong song is skipped).
 2. --whisper: listens to the song itself (faster-whisper, runs on this PC):
      - hardly any words heard     -> marks it instrumental ("[instrumental]"),
        and the iPod says "This song has no words"
      - untimed lyrics             -> times each line by matching it to the
        words it hears
      - nothing found anywhere     -> writes what it hears, timed, marked
        "[re:auto]" so the iPod can show they're automatic

  py more_lyrics.py              -> step 1
  py more_lyrics.py --whisper    -> step 1, then step 2
  py more_lyrics.py --whisper --listen-only  -> step 2 only
  py more_lyrics.py --test       -> self-check, no network
"""
import difflib, json, re, sys, time, pathlib, threading, urllib.parse, urllib.request
from concurrent.futures import ThreadPoolExecutor

HOME = pathlib.Path.home()
MUSIC = HOME / "Music"
LIBRARY = MUSIC / "Library"
REPORT = MUSIC / "more_lyrics_report.txt"
AUDIO = {".mp3", ".flac", ".m4a", ".aac", ".ogg", ".opus", ".wav", ".wma", ".aiff", ".aif", ".ape", ".wv"}
TIME = re.compile(r"\[(\d{1,2}):(\d{2})(?:[.:](\d{1,3}))?\]")
INSTR = "[instrumental]\n"


# ---------------------------------------------------------------- helpers
def lrc_of(p):
    return p.with_suffix(".lrc")


def state(p):
    """'none', 'plain', 'timed' or 'instr' for a song's lyrics"""
    f = lrc_of(p)
    if not f.exists():
        return "none"
    t = f.read_text(encoding="utf-8", errors="ignore")
    if t.strip().lower().startswith("[instrumental]"):
        return "instr"
    return "timed" if TIME.search(t) else "plain"


def times(lrc):
    out = []
    for m in TIME.finditer(lrc):
        frac = (m.group(3) or "0").ljust(3, "0")[:3]
        out.append(int(m.group(1)) * 60 + int(m.group(2)) + int(frac) / 1000)
    return out


def fits(lrc, secs):
    """timed lyrics that plausibly belong to a song this long"""
    t = times(lrc)
    if len(t) < 4:
        return False
    if not secs:
        return True
    return t[-1] <= secs + 8 and t[-1] >= secs * 0.35


def tags(path):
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
    artist, title = g("artist") or g("albumartist"), g("title")
    if not title:
        title = re.sub(r"^\d+\s*[-.]\s+", "", path.stem)
    if not artist:
        artist = path.parent.parent.name
    secs = f.info.length if f and getattr(f, "info", None) and f.info.length else 0
    return artist, title, secs


def clean_title(t):
    t = re.sub(r"\s*[\(\[][^)\]]*(feat|ft\.|with |remaster|version|edit|live|mix|explicit|prod)[^)\]]*[\)\]]", "", t, flags=re.I)
    return t.strip()


def main_artist(a):
    return re.split(r"\s*(?:;|/|&| feat\.? | ft\.? | x | with )\s*", a or "", flags=re.I)[0].strip()


def lrclib_instrumental(artist, title, secs):
    q = {"artist_name": artist, "track_name": title}
    if secs:
        q["duration"] = int(round(secs))
    try:
        req = urllib.request.Request("https://lrclib.net/api/get?" + urllib.parse.urlencode(q),
                                     headers={"User-Agent": "AsherOS-MoreLyrics/1.0"})
        with urllib.request.urlopen(req, timeout=20) as r:
            return bool(json.loads(r.read().decode("utf-8")).get("instrumental"))
    except Exception:
        return False


# ---------------------------------------------------------------- step 1: other sites
def other_sites(song, st):
    import syncedlyrics
    artist, title, secs = tags(song)
    terms = list(dict.fromkeys([f"{clean_title(title)} {main_artist(artist)}", f"{clean_title(title)} {artist}"]))
    for term in terms:
        for prov in ("Musixmatch", "NetEase", "Megalobiz"):
            try:
                lrc = syncedlyrics.search(term, synced_only=True, providers=[prov])
            except Exception:
                lrc = None
            if lrc and fits(lrc, secs):
                return lrc, "timed:" + prov
    if st == "none":
        if lrclib_instrumental(artist, title, secs):
            return INSTR, "instrumental"
        for prov in ("Musixmatch", "Genius"):
            try:
                txt = syncedlyrics.search(terms[0], plain_only=True, providers=[prov])
            except Exception:
                txt = None
            if txt and len(txt.split()) > 20:
                return txt.strip() + "\n", "plain:" + prov
    return None, None


# ---------------------------------------------------------------- step 2: listen
_model = None
def model():
    global _model
    if _model is None:
        from faster_whisper import WhisperModel
        import numpy as np
        try:                                          # the graphics card if it works...
            _model = WhisperModel("small", device="cuda", compute_type="float16")
            list(_model.transcribe(np.zeros(16000, dtype=np.float32))[0])
            print("Listening with the graphics card", flush=True)
        except Exception:                             # ...otherwise the processor
            _model = WhisperModel("small", device="cpu", compute_type="int8")
            print("Listening with the processor", flush=True)
    return _model


def load_audio(song, sr=16000):
    """the song as 16 kHz mono floats (own decoder: newer PyAV broke faster-whisper's)"""
    import av, numpy as np
    out = []
    with av.open(str(song)) as c:
        rs = av.AudioResampler(format="s16", layout="mono", rate=sr)
        for fr in c.decode(audio=0):
            out += [r.to_ndarray().reshape(-1) for r in rs.resample(fr)]
        out += [r.to_ndarray().reshape(-1) for r in rs.resample(None)]
    if not out:
        return np.zeros(sr, np.float32)
    return np.concatenate(out).astype(np.float32) / 32768.0


def hear(song):
    """[(start, end, word)] heard in the song"""
    segs, _ = model().transcribe(load_audio(song), word_timestamps=True, vad_filter=True,
                                 condition_on_previous_text=False)
    words = []
    for s in segs:
        for w in (s.words or []):
            words.append((w.start, w.end, w.word.strip()))
    return words


def norm(w):
    return re.sub(r"[^a-z0-9']", "", w.lower())


def fmt(t):
    t = max(0.0, t)
    return f"[{int(t // 60):02d}:{t % 60:05.2f}]"


def align(plain, words):
    """time each line of untimed lyrics by matching its words to the heard words"""
    lines = [l.strip() for l in plain.splitlines()]
    lyr, owner = [], []
    for i, l in enumerate(lines):
        for w in l.split():
            if norm(w):
                lyr.append(norm(w)); owner.append(i)
    heard = [norm(w[2]) for w in words]
    sm = difflib.SequenceMatcher(None, lyr, heard, autojunk=False)
    start = {}
    for a, b, n in sm.get_matching_blocks():
        for k in range(n):
            start.setdefault(owner[a + k], words[b + k][0])
    if len(start) < max(3, len([l for l in lines if l]) // 4):
        return None                                   # too little matched to trust
    out, last = [], 0.0
    for i, l in enumerate(lines):
        if not l:
            continue
        if i in start:
            last = max(last, start[i])
        else:                                         # between two known lines
            nxt = min((start[j] for j in start if j > i), default=last + 3)
            last = last + max(0.5, (nxt - last) / 2)
        out.append(fmt(last) + l)
    return "\n".join(out) + "\n"


def from_hearing(words):
    """no lyrics anywhere: what was heard, one line per pause or ~8 words"""
    out, cur, t0, prev = [], [], None, None
    for s, e, w in words:
        if cur and (s - prev > 0.9 or len(cur) >= 8):
            out.append(fmt(t0) + " ".join(cur)); cur = []
        if not cur:
            t0 = s
        cur.append(w); prev = e
    if cur:
        out.append(fmt(t0) + " ".join(cur))
    return "[re:auto]\n" + "\n".join(out) + "\n"


# ---------------------------------------------------------------- run
def run(use_whisper):
    songs = sorted(f for f in LIBRARY.rglob("*") if f.is_file() and f.suffix.lower() in AUDIO)
    todo = [(s, state(s)) for s in songs]
    todo = [(s, st) for s, st in todo if st in ("none", "plain")]
    print(f"Songs: {len(songs)}   without lyrics or untimed: {len(todo)}", flush=True)
    counts, lock = {}, threading.Lock()

    def one(item):
        i, (s, st) = item
        lrc, how = other_sites(s, st)
        with lock:
            if lrc:
                lrc_of(s).write_text(lrc, encoding="utf-8")
                counts[how] = counts.get(how, 0) + 1
            if (i + 1) % 25 == 0:
                print(f"  {i + 1}/{len(todo)} asked around", flush=True)

    if "--listen-only" not in sys.argv:
        with ThreadPoolExecutor(max_workers=3) as ex:
            list(ex.map(one, enumerate(todo)))
        print("Other sites:", counts, flush=True)

    if use_whisper:
        left = [s for s in songs if state(s) in ("none", "plain")]
        print(f"Listening to {len(left)} songs (this can take a while)...", flush=True)
        for i, s in enumerate(left):
            try:
                words = hear(s)
            except Exception as e:
                print("  skip:", s.name, e, flush=True)
                continue
            st = state(s)
            if len(words) < 15:
                lrc_of(s).write_text(INSTR, encoding="utf-8"); how = "instrumental (heard)"
            elif st == "plain":
                timed = align(lrc_of(s).read_text(encoding="utf-8", errors="ignore"), words)
                if not timed:
                    continue
                lrc_of(s).write_text(timed, encoding="utf-8"); how = "timed by listening"
            else:
                lrc_of(s).write_text(from_hearing(words), encoding="utf-8"); how = "written by listening"
            counts[how] = counts.get(how, 0) + 1
            if (i + 1) % 10 == 0:
                print(f"  {i + 1}/{len(left)} listened", flush=True)

    final = {}
    for s in songs:
        k = state(s); final[k] = final.get(k, 0) + 1
    lines = ["This run: " + ", ".join(f"{k} {v}" for k, v in counts.items()),
             f"Now: {final.get('timed', 0)} timed, {final.get('plain', 0)} untimed, "
             f"{final.get('instr', 0)} instrumental, {final.get('none', 0)} still none", ""]
    lines += ["  " + str(s.relative_to(LIBRARY)) for s in songs if state(s) == "none"]
    REPORT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("\n".join(lines[:2]))


def self_test():
    assert times("[01:02.50]a\n[00:03]b") == [62.5, 3.0]
    lrc = "\n".join(f"[00:{i * 10:02d}.00]x" for i in range(6))
    assert fits(lrc, 60) and not fits(lrc, 400) and not fits("[00:01.00]x", 60)
    words = [(1.0, 1.2, "hello"), (1.3, 1.5, "there"), (5.0, 5.2, "second"), (5.3, 5.5, "line"),
             (9.0, 9.2, "third"), (9.3, 9.5, "one"), (12.0, 12.2, "fourth"), (12.3, 12.6, "bit")]
    a = align("Hello there\nSecond line\nThird one\nFourth bit", words)
    assert a.splitlines()[1].startswith("[00:05.00]") and a.splitlines()[3].startswith("[00:12.00]"), a
    h = from_hearing(words)
    assert h.startswith("[re:auto]") and "[00:01.00]hello there" in h, h
    import os, subprocess, tempfile
    tmp = os.path.join(tempfile.mkdtemp(), "t.mp3")
    if subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "sine=f=440:d=2", tmp]).returncode == 0:
        a = load_audio(tmp)
        assert 31000 < len(a) < 33000 and abs(a).max() > 0.1, len(a)
    print("self-test ok")


if __name__ == "__main__":
    if "--test" in sys.argv:
        self_test()
    else:
        run("--whisper" in sys.argv)
