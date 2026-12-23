"""Make the screenshots and GIFs for the release notes from the simulator.

Runs the native simulator in capture mode (SIM_CAPTURE, see simulator/main.cpp),
which plays a fixed script on a virtual clock with the recorded aircraft, and
turns the frames into:

    docs/releases/<version>/<screen>.png   one per screen, round like the display
    docs/releases/<version>/<clip>.gif     short animations, each under 2 MB

Usage, after building the native simulator (simulator/README.md):

    python tools/release_media.py v0.1.0
    python tools/release_media.py v0.1.0 --sim path/to/simulator
    python tools/release_media.py v0.1.0 --frames dir   # use frames saved before

Needs Pillow (pip install pillow). The simulator runs without a window
(SDL_VIDEODRIVER=offscreen) unless that variable is already set.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
MAX_GIF_BYTES = 2 * 1024 * 1024
GIF_SIZES = [480, 420, 360, 300, 240]  # Tried in this order until the GIF fits
CLIP_FRAME = re.compile(r"^(?P<clip>.+)-(?P<index>\d{3})\.bmp$")
# Filler for the unused palette entry: a color the UI never uses, so no
# pixel of the display is mapped to the transparent entry.
UNUSED_COLOR = (255, 0, 255)


def find_simulator():
    for name in ("simulator", "simulator.exe"):
        path = ROOT / "simulator" / "build" / name
        if path.is_file():
            return path
    return None


def run_simulator(sim, out_dir):
    env = dict(os.environ)
    env["SIM_CAPTURE"] = str(out_dir)
    env.setdefault("SDL_VIDEODRIVER", "offscreen")
    print(f"Running {sim} in capture mode ...")
    result = subprocess.run([str(sim)], env=env, timeout=900, capture_output=True, text=True)
    if result.returncode != 0 or "Capture done" not in result.stdout:
        sys.stdout.write(result.stdout)
        sys.stderr.write(result.stderr)
        sys.exit(f"The simulator did not finish the capture (exit code {result.returncode})")
    for line in result.stdout.splitlines():
        if line.startswith("Capture:"):
            print(line)


def round_mask(size, scale=4):
    """Anti-aliased circle mask: 255 on the display, 0 outside it."""
    big = Image.new("L", (size * scale, size * scale), 0)
    ImageDraw.Draw(big).ellipse((0, 0, size * scale - 1, size * scale - 1), fill=255)
    return big.resize((size, size), Image.LANCZOS)


def save_png(bmp, png):
    image = Image.open(bmp).convert("RGB")
    rgba = image.convert("RGBA")
    rgba.putalpha(round_mask(image.width))
    rgba.save(png, optimize=True)


def make_gif(frames, gif, size, frame_ms):
    images = [Image.open(f).convert("RGB") for f in frames]
    if size != images[0].width:
        images = [im.resize((size, size), Image.LANCZOS) for im in images]

    # One palette for all frames, from a sample of them, with the last entry
    # kept free for the transparent corners.
    sample = images[:: max(1, len(images) // 8)]
    sheet = Image.new("RGB", (size, size * len(sample)))
    for i, im in enumerate(sample):
        sheet.paste(im, (0, size * i))
    palette = sheet.quantize(colors=255, method=Image.Quantize.MEDIANCUT)
    colors = palette.getpalette()[: 255 * 3]
    colors += [0, 0, 0] * (255 - len(colors) // 3)
    palette.putpalette(colors + list(UNUSED_COLOR))

    outside = round_mask(size, scale=1).point(lambda v: 255 if v < 128 else 0)
    out = []
    for im in images:
        p = im.quantize(palette=palette, dither=Image.Dither.NONE)
        p.paste(255, mask=outside)
        out.append(p)
    out[0].save(gif, save_all=True, append_images=out[1:], duration=frame_ms, loop=0,
                transparency=255, disposal=2, optimize=False)
    return gif.stat().st_size


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("version", help="release version, for example v0.1.0")
    parser.add_argument("--sim", type=Path, help="path to the native simulator")
    parser.add_argument("--frames", type=Path, help="use BMP frames from this directory")
    parser.add_argument("--frame-ms", type=int, default=80,
                        help="time per GIF frame, the same as kClipFrameMs (default 80)")
    args = parser.parse_args()

    if not re.fullmatch(r"v\d+\.\d+\.\d+(-[0-9A-Za-z.]+)?", args.version):
        sys.exit(f"Not a version: {args.version}")
    out_dir = ROOT / "docs" / "releases" / args.version
    out_dir.mkdir(parents=True, exist_ok=True)

    temp = None
    if args.frames:
        frames_dir = args.frames
    else:
        sim = args.sim or find_simulator()
        if sim is None or not Path(sim).is_file():
            sys.exit("Simulator not found: build it first (simulator/README.md) or pass --sim")
        temp = tempfile.mkdtemp(prefix="flight-radar-capture-")
        frames_dir = Path(temp)
        run_simulator(Path(sim).resolve(), frames_dir)

    try:
        stills = []
        clips = {}
        for bmp in sorted(frames_dir.glob("*.bmp")):
            match = CLIP_FRAME.match(bmp.name)
            if match:
                clips.setdefault(match["clip"], []).append(bmp)
            else:
                stills.append(bmp)
        if not stills and not clips:
            sys.exit(f"No frames in {frames_dir}")

        for bmp in stills:
            png = out_dir / (bmp.stem + ".png")
            save_png(bmp, png)
            print(f"{png.relative_to(ROOT)}  {png.stat().st_size // 1024} KB")

        for clip, frames in sorted(clips.items()):
            gif = out_dir / (clip + ".gif")
            for size in GIF_SIZES:
                bytes_ = make_gif(frames, gif, size, args.frame_ms)
                if bytes_ <= MAX_GIF_BYTES:
                    break
            else:
                print(f"Warning: {gif.name} is still {bytes_ // 1024} KB at {size} px")
            print(f"{gif.relative_to(ROOT)}  {len(frames)} frames, {size} px, "
                  f"{bytes_ // 1024} KB")
    finally:
        if temp:
            shutil.rmtree(temp, ignore_errors=True)


if __name__ == "__main__":
    main()
