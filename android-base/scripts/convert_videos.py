"""Convierte vídeos .bk2 (Bink 1, p. ej. un pack HD) a .mp4 H.264 720p30 sin audio y genera index.tsv.

    python3 -I convert_videos.py <carpeta con .bk2> <salida>     -> <salida>/{gow1,gow2}/*.mp4 + index.tsv

El juego se deduce de la carpeta (gow1/... o gow2/...). Requiere ffmpeg.
"""
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

src, dst = sys.argv[1], sys.argv[2]
jobs = []
for base, _, files in os.walk(src):
    parts = [p.lower() for p in os.path.relpath(base, src).split(os.sep) + os.path.abspath(src).split(os.sep)]
    game = next((p for p in parts if p in ("gow1", "gow2")), None)
    for f in sorted(files):
        if f.lower().endswith(".bk2") and game:
            jobs.append((game, os.path.join(base, f), os.path.splitext(f)[0]))
if not jobs:
    sys.exit("error: no hay .bk2 bajo carpetas gow1/ o gow2/")


def conv(job):
    game, path, name = job
    os.makedirs(os.path.join(dst, game), exist_ok=True)
    out = os.path.join(dst, game, name + ".mp4")
    if os.path.exists(out) and os.path.getsize(out) > 0:
        return job, 0, ""
    tmp = out + ".part.mp4"
    r = subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-y", "-i", path, "-map", "0:v:0", "-an",
                        "-vf", "scale=1280:720:flags=lanczos,fps=30", "-c:v", "libx264", "-preset", "medium",
                        "-crf", "19", "-pix_fmt", "yuv420p", "-movflags", "+faststart", tmp],
                       capture_output=True, text=True)
    if r.returncode == 0:
        os.replace(tmp, out)
    return job, r.returncode, r.stderr[-300:]


fails = 0
with ThreadPoolExecutor(max(1, (os.cpu_count() or 4) // 4)) as ex:
    for job, rc, err in ex.map(conv, jobs):
        fails += bool(rc)
        print("FALLO" if rc else "ok", job[0], job[2], err if rc else "", flush=True)
for game in sorted({j[0] for j in jobs}):
    d = os.path.join(dst, game)
    names = sorted(f[:-4] for f in os.listdir(d) if f.endswith(".mp4") and not f.endswith(".part.mp4"))
    with open(os.path.join(d, "index.tsv"), "w", newline="\n") as fh:
        fh.writelines(f"{n}\t{n}.mp4\n" for n in names)
print(f"{len(jobs)} vídeos, {fails} fallos")
sys.exit(1 if fails else 0)
