#!/usr/bin/env python3
"""Takes the pictures of the manual from the plugin's own window, and crops them. Linux, with xvfb, xdotool,
ImageMagick and Pillow. It takes a few minutes, since the nebula is drawn without a graphics card.

Usage: tools/manual/pictures.py <build folder> <sound.wav> [name ...]

A shot is: seconds to wait, what nebula-preview gets, gestures of the mouse, and the crops to make. Places are in design
pixels, as in plugin/ui: the whole window is 1440 x 720."""
import concurrent.futures, os, subprocess, sys, tempfile
from pathlib import Path
from PIL import Image

out = Path(__file__).resolve().parents[2] / "docs/manual/img"
S = 1.5   # screen pixels in a design pixel, with scale=200

ALL = (0, 0, 1440, 720)
SKY = (110, 76, 1330, 420)
GRAIN, POSITION = (92, 92, 682, 348), (696, 92, 1348, 348)
LEFT, MIDDLE, RIGHT = (92, 362, 501, 691), (515, 362, 924, 691), (938, 362, 1348, 691)
RECAST, SPECTRAL, COMB, SINK = (92, 362, 388, 691), (401, 362, 1039, 691), (1052, 362, 1194, 691), (1207, 362, 1348, 691)
BOTTOM = (92, 362, 1348, 691)

def move(x, y): return ["mousemove", str(round(x * S)), str(round(y * S))]
def click(x, y): return move(x, y) + ["sleep", "0.4", "click", "1", "sleep", "0.8"]
def drag(a, b, let_go=True):
    steps = move(*a) + ["sleep", "0.4", "mousedown", "1"]
    for i in range(1, 11):
        steps += move(a[0] + (b[0] - a[0]) * i / 10, a[1] + (b[1] - a[1]) * i / 10) + ["sleep", "0.15"]
    return steps + (["mouseup", "1", "sleep", "0.8"] if let_go else ["sleep", "0.6"])

shots = {
    "hero": (45, ["size=700", "density=24", "position=500", "texture=40", "width=140"], [], {"sky-hero": (0, 76, 1440, 420)}),
    "main": (40, ["size=260", "density=14", "position=400", "texture=30", "mix=70"], [], {"main": ALL}),
    "adv": (30, ["adv", "algorithm=Orbit", "texture=35", "shape=25", "roam=20"], [], {"adv": ALL, "grain": GRAIN, "position": POSITION, "orbit": LEFT}),
    "fx": (30, ["fx", "siftOn=On", "smearOn=On", "auroraOn=On", "recastOn=On"], [], {"fx": ALL, "recast": RECAST, "spectral": SPECTRAL}),
    "comb": (12, ["fx", "combOn=On"], click(1122, 386), {"comb": BOTTOM}),
    "sink": (20, ["fx", "sinkOn=On"], click(1277, 386), {"sink": BOTTOM}),
    "drift": (15, ["adv", "algorithm=Drift"], [], {"drift": LEFT}),
    "halo": (15, ["adv", "algorithm=Halo"], [], {"halo": LEFT}),
    "tide": (15, ["adv", "algorithm=Tide"], [], {"tide": LEFT}),
    "afterimage": (18, ["adv", "algorithm=Afterimage"], [], {"afterimage": LEFT}),
    "spatial": (12, ["adv", "cleanLowOn=On", "spread=60", "width=130"], [], {"spatial": RIGHT}),
    "modulation": (10, ["adv", "lfo1Bank=Heart", "lfo1Smooth=20"], [], {"modulation": MIDDLE}),
    "bank": (10, ["adv", "lfo1Bank=Float"], click(606, 433), {"bank": MIDDLE}),
    "link": (10, ["adv"], drag((758, 396), (253, 254)), {"link": (92, 200, 682, 348)}),
    "presets": (14, ["presets"], [], {"presets": (84, 424, 1356, 706)}),
    "save": (8, ["save"], [], {"save": (84, 424, 1356, 706)}),
    "about": (14, ["about"], [], {"about": (30, 0, 770, 430)}),
    "gear": (0, [], click(1380, 38), {"gear": (1160, 0, 1440, 362)}),
    "typing": (8, [], click(478, 484), {"typing": (380, 410, 580, 590)}),
    "sky-size-low": (30, ["size=15", "density=6"], [], {"sky-size-low": SKY}),
    "sky-size-high": (30, ["size=1600", "density=6"], [], {"sky-size-high": SKY}),
    "sky-density-low": (30, ["density=0.6"], [], {"sky-density-low": SKY}),
    "sky-density-high": (30, ["density=60"], [], {"sky-density-high": SKY}),
    "sky-position-low": (30, ["position=0"], [], {"sky-position-low": SKY}),
    "sky-position-high": (30, ["position=3800"], [], {"sky-position-high": SKY}),
    "sky-texture-low": (30, ["texture=0", "density=14"], [], {"sky-texture-low": SKY}),
    "sky-texture-high": (30, ["texture=100", "density=14"], [], {"sky-texture-high": SKY}),
}

def take(name, build, sound):
    seconds, arguments, gestures, crops = shots[name]
    with tempfile.TemporaryDirectory() as work:
        picture = Path(work) / "window.png"
        script = f'"{build}/nebula-preview" "{sound}" scale=200 {" ".join(arguments)} > /dev/null 2>&1 & p=$!; sleep 3; xdotool mousemove 2390 1290; sleep {seconds}; '
        if gestures:
            script += f'xdotool {" ".join(gestures)}; sleep 7; '
        script += f'import -window "$(xdotool search --name "^Nebula$" | tail -1)" "{picture}"; kill $p'
        subprocess.run(["xvfb-run", "-a", "-s", "-screen 0 2400x1300x24", "bash", "-c", script], check=False,
                       env={**os.environ, "LIBGL_ALWAYS_SOFTWARE": "1"}, stderr=subprocess.DEVNULL)
        window = Image.open(picture).convert("RGB")
        for crop, box in crops.items():
            part = window.crop([round(v * S) for v in box])
            if crop.startswith("sky-") and crop != "sky-hero":
                part = part.resize((part.width * 2 // 3, part.height * 2 // 3), Image.LANCZOS)
            part.save(out / f"{crop}.webp", quality=92 if crop.startswith("sky-") else 86, method=6)
    return name

if __name__ == "__main__":
    build, sound = (Path(p).resolve() for p in sys.argv[1:3])
    out.mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        for done in pool.map(lambda n: take(n, build, sound), sys.argv[3:] or shots):
            print(done, flush=True)
