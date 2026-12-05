#!/usr/bin/env python3
"""Turn any short video or GIF into an Asher OS live wallpaper.
Usage: python video_to_awp.py input.mp4 name [fps=10] [seconds=6]
Writes name.awp (320x240), name_p.awp (224x168) and name_s.awp (160x120).
Needs ffmpeg installed. Copy all three to /.rockbox/asher/wallpaper/ on the
iPod, then add "name" to wps[] in apps/asher/asher_theme.c (docs/CUSTOMIZE.md)."""
import subprocess, sys, struct, tempfile, glob, os
from PIL import Image
import numpy as np

src, name = sys.argv[1], sys.argv[2]
fps = int(sys.argv[3]) if len(sys.argv) > 3 else 10
secs = float(sys.argv[4]) if len(sys.argv) > 4 else 6
W, H = 320, 240
tmp = tempfile.mkdtemp()
subprocess.check_call(["ffmpeg", "-v", "error", "-i", src, "-t", str(secs), "-vf",
    f"fps={fps},scale={W}:{H}:force_original_aspect_ratio=increase,crop={W}:{H}",
    os.path.join(tmp, "f%04d.png")])
frames = [Image.open(p).convert("RGB") for p in sorted(glob.glob(os.path.join(tmp, "f*.png")))]

for suffix, size in (("", (W, H)), ("_p", (224, 168)), ("_s", (160, 120))):
    with open(name + suffix + ".awp", "wb") as f:
        f.write(b"AWP1" + struct.pack("<HHHH", size[0], size[1], len(frames), 1000 // fps))
        for im in frames:
            a = np.asarray(im.resize(size, Image.LANCZOS), dtype=np.uint16)
            v = ((a[..., 0] >> 3) << 11) | ((a[..., 1] >> 2) << 5) | (a[..., 2] >> 3)
            f.write(v.astype("<u2").tobytes())
print(len(frames), "frames written to", name + ".awp, " + name + "_p.awp, " + name + "_s.awp")
