#!/usr/bin/env python3
"""Makes the sounds of the manual: a phrase of electric piano, synthesised here, through the plugin's own
processor. Needs ffmpeg and numpy.

Usage: tools/manual/sounds.py <build folder>"""
import base64, json, subprocess, sys, tempfile
from pathlib import Path
import numpy as np

root = Path(__file__).resolve().parents[2]
out = root / "docs/manual/sound"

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

def piano():
    """Two bars at 100 BPM: a melody over two chords, then four seconds of silence for the tails. Stereo, 44100 Hz."""
    rate, step = 44100, 0.15   # a sixteenth note
    # start and length in steps, note, strength
    notes = [(0, 14, 41, .7), (0, 14, 56, .4), (0, 14, 60, .4), (0, 14, 63, .4), (0, 2, 67, .8), (3, 2, 68, .7), (6, 2, 72, .9), (8, 5, 70, .7),
             (13, 1, 68, .5), (14, 2, 67, .7), (16, 14, 37, .7), (16, 14, 53, .4), (16, 14, 56, .4), (16, 14, 60, .4),
             (16, 3, 65, .8), (19, 2, 67, .6), (21, 2, 68, .7), (23, 1, 72, .6), (24, 7, 75, .9)]
    out = np.zeros((int(rate * (32 * step + 4)), 2))
    for start, length, note, strength in notes:
        held = length * step
        t = np.arange(int(rate * (held + .25))) / rate
        turn = 2 * np.pi * 440 * 2 ** ((note - 69) / 12) * t
        body = np.sin(turn + 1.5 * strength * np.exp(-t * 2.2) * np.sin(turn))
        tine = np.sin(turn + .9 * strength * np.exp(-t * 14) * np.sin(14 * turn)) if note < 84 else body
        fade = np.minimum(1, t / .002) * np.exp(-t * (.7 + note / 60)) * np.clip((held + .25 - t) / .25, 0, 1) ** 2
        at, place = int(rate * start * step), .5 + (note - 60) / 90
        sound = strength * fade * (.65 * body + .35 * tine)
        out[at:at + len(t)] += sound[:, None] * [np.sqrt(1 - place), np.sqrt(place)]
    return np.tanh(out * .7)

build = Path(sys.argv[1]).resolve()
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory() as folder:
    work = Path(folder)
    # nebula-presets plays at 100 BPM too.
    (work / "piano.raw").write_bytes((piano() * 32767).astype("<i2").tobytes())
    ffmpeg("-f", "s16le", "-ar", 44100, "-ac", 2, "-i", work / "piano.raw", work / "piano.wav")
    level = "loudnorm=I=-18:TP=-2,"
    end = "afade=t=out:st=8.2:d=0.6"
    ffmpeg("-i", work / "piano.wav", "-af", level + "atrim=0:5.6", "-ac", 2, "-ar", 44100, "-b:a", "80k", out / "dry.mp3")
    for name, settings in sounds.items():
        preset = work / f"{name}.nebula"
        preset.write_text(json.dumps({"nebulaPreset": 1, "name": name, "values": {"mix": 100, "texture": 0, **settings}}))
        run(build / "nebula-presets", preset, work / "piano.wav", "--write", work)
        ffmpeg("-i", work / f"{name} - piano.wav", "-af", level + end, "-ar", 44100, "-b:a", "96k", out / f"{name}.mp3")
    # For the sketch of grains, inside a script, because a page opened from a folder may not read other files.
    ffmpeg("-i", work / "piano.wav", "-af", level + "atrim=0:4.8", "-ar", 44100, "-ac", 1, "-b:a", "56k", work / "sketch.mp3")
    data = base64.b64encode((work / "sketch.mp3").read_bytes()).decode()
    (out / "piano.js").write_text(f"window.piano = '{data}';\n")
