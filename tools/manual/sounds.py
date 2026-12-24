#!/usr/bin/env python3
"""Makes the sounds of the manual: the trumpet of tests/audio through the plugin's own processor. Needs ffmpeg.

Usage: tools/manual/sounds.py <build folder>"""
import base64, json, subprocess, sys, tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[2]
out = root / "docs/manual/sound"
trumpet = root / "tests/audio/trumpet.wav"

sounds = {
    "cloud": {"size": 420, "density": 26, "position": 300, "texture": 55},
    "dots": {"size": 45, "density": 0.8, "position": 120, "texture": 20},
    "sync": {"sync": True, "sizeNote": "1/32", "densityNote": "1/16", "positionNote": "1/8", "texture": 0},
    "drift": {"algorithm": "Drift", "size": 260, "density": 10, "driftReach": 1100, "driftRate": 0.25, "driftWander": 70},
    "orbit": {"algorithm": "Orbit", "size": 180, "density": 8, "orbitRadius": 90, "orbitRate": 0.35, "orbitGap": 330},
    "halo": {"algorithm": "Halo", "size": 240, "density": 10, "haloGlow": 85, "haloBloom": 5000, "haloDiffuse": 20},
    "tide": {"algorithm": "Tide", "size": 240, "density": 10, "tideFlow": 700, "tideRate": 0.4, "tideSwell": 70},
    "afterimage": {"algorithm": "Afterimage", "size": 160, "density": 8, "outLevel": -9, "afterExpose": 85, "afterRate": 2, "afterLinger": 9000},
    "recast": {"recastOn": True, "recastMatter": "ORGAN", "size": 200, "density": 10},
    "sift": {"siftOn": True, "siftAmount": 82, "size": 200, "density": 10},
    "smear": {"smearOn": True, "smearAmount": 90, "smearLength": 2200, "size": 200, "density": 10},
    "aurora": {"auroraOn": True, "auroraWidth": 100, "auroraRate": 70, "size": 200, "density": 10},
    "comb": {"combOn": True, "combFreq": 87, "combRing": 2500, "combAmount": 75, "size": 120, "density": 6},
    "sink": {"sinkOn": True, "sinkCycle": "2 BARS", "sinkDepth": 7, "sinkTail": 6000, "size": 240, "density": 12},
}

def run(*command): subprocess.run([str(c) for c in command], check=True)
def ffmpeg(*arguments): run("ffmpeg", "-v", "error", "-y", *arguments)

build = Path(sys.argv[1]).resolve()
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory() as folder:
    work = Path(folder)
    # nebula-presets plays at 100 BPM and the loop is at 90. Four seconds of silence let the tails be heard.
    ffmpeg("-i", trumpet, "-af", "atempo=1.11111,apad=pad_dur=4", "-ar", 44100, work / "trumpet.wav")
    level = "loudnorm=I=-18:TP=-2,"
    end = "afade=t=out:st=8.2:d=0.6"
    ffmpeg("-i", work / "trumpet.wav", "-af", level + "atrim=0:5.6", "-ac", 2, "-ar", 44100, "-b:a", "80k", out / "dry.mp3")
    for name, settings in sounds.items():
        preset = work / f"{name}.nebula"
        preset.write_text(json.dumps({"nebulaPreset": 1, "name": name, "values": {"mix": 100, "texture": 0, **settings}}))
        run(build / "nebula-presets", preset, work / "trumpet.wav", "--write", work)
        ffmpeg("-i", work / f"{name} - trumpet.wav", "-af", level + end, "-ar", 44100, "-b:a", "96k", out / f"{name}.mp3")
    # For the sketch of grains, inside a script, because a page opened from a folder may not read other files.
    ffmpeg("-i", trumpet, "-ac", 1, "-b:a", "56k", work / "sketch.mp3")
    data = base64.b64encode((work / "sketch.mp3").read_bytes()).decode()
    (out / "trumpet.js").write_text(f"window.trumpet = '{data}';\n")
