#!/usr/bin/env python3
"""Writes the parts of docs/manual/index.html that come from the plugin: the list of settings, the shapes of the LFOs,
the Factory presets and the sizes of the pictures. The text around them is written by hand.

Usage: NEBULA_SETTINGS=/tmp/settings.json nebula_plugin_tests -tc="the manual has every setting"
       tools/manual/settings.py /tmp/settings.json"""
import html, json, re, sys
from pathlib import Path
from PIL import Image

root = Path(__file__).resolve().parents[2]
page = root / "docs/manual/index.html"
settings = {s["id"]: s for s in json.loads(Path(sys.argv[1]).read_text())}

# Each row: the name on screen, the setting, and the one that takes over in SYNC.
groups = [
    ("MAIN", [("SIZE", "size", "sizeNote"), ("DENSITY", "density", "densityNote"), ("POSITION", "position", "positionNote"), ("PITCH", "pitch"),
              ("TEXTURE", "texture"), ("FREEZE", "freeze"), ("MIX", "mix"), ("SYNC", "sync"), ("BYPASS", "bypass")]),
    ("Grain engine", [("SHAPE", "shape"), ("SPREAD", "spread"), ("JITTER", "jitter"), ("REVERSE", "reverse")]),
    ("Position", [("FREEZE", "freezeMode"), ("START", "freezeStart"), ("LENGTH", "freezeLength"), ("RANGE", "range", "rangeNote"), ("ROAM", "roam"),
                  ("STRETCH", "stretch"), ("RETURN", "stretchTime", "stretchTimeNote"), ("MEMORY", "memory")]),
    ("Spatial and levels", [("WIDTH", "width"), ("PAN", "pan"), ("MONO LOW", "monoLow"), ("CLEAN LOW", "cleanLowOn"), ("CLEAN LOW, frequency", "cleanLow"),
                            ("IN", "inLevel"), ("OUT", "outLevel")]),
    ("Algorithm", [("ALGORITHM", "algorithm")]),
    ("DRIFT", [("REACH", "driftReach", "driftReachNote"), ("RATE", "driftRate", "driftRateNote"), ("WANDER", "driftWander"), ("REVERSE", "driftReverse")]),
    ("ORBIT", [("RADIUS", "orbitRadius"), ("RATE", "orbitRate", "orbitRateNote"), ("GAP", "orbitGap", "orbitGapNote"), ("RESONANCE", "orbitResonance"), ("PLAY", "orbitPlay")]),
    ("HALO", [("GLOW", "haloGlow"), ("DIFFUSE", "haloDiffuse"), ("BLOOM", "haloBloom", "haloBloomNote"), ("TINT", "haloTint")]),
    ("TIDE", [("FLOW", "tideFlow", "tideFlowNote"), ("RATE", "tideRate", "tideRateNote"), ("SWELL", "tideSwell"), ("WAVES", "tideWaves")]),
    ("AFTERIMAGE", [("EXPOSE", "afterExpose"), ("RATE", "afterRate", "afterRateNote"), ("LINGER", "afterLinger", "afterLingerNote"), ("BLUR", "afterBlur")]),
    ("LFO 1 and LFO 2", [("Shape, the first five", "lfo1Shape"), ("Shape, the rest of the bank", "lfo1Bank"), ("RATE", "lfo1Rate", "lfo1RateNote"), ("DEPTH", "lfo1Depth"),
                         ("LEAN", "lfo1Lean"), ("WILD", "lfo1Wild"), ("SMOOTH", "lfo1Smooth"), ("START", "lfo1Phase"), ("Target", "lfo1Target")]),
    ("RECAST", [("RECAST", "recastOn"), ("MATTER", "recastMatter"), ("AMOUNT", "recastAmount"), ("NOTES", "recastNotes"), ("BRIGHT", "recastBright")]),
    ("SIFT", [("SIFT", "siftOn"), ("FFT", "siftSize"), ("AMOUNT", "siftAmount"), ("TILT", "siftTilt")]),
    ("SMEAR", [("SMEAR", "smearOn"), ("AMOUNT", "smearAmount"), ("LENGTH", "smearLength", "smearLengthNote")]),
    ("AURORA", [("AURORA", "auroraOn"), ("WIDTH", "auroraWidth"), ("RATE", "auroraRate")]),
    ("COMB", [("COMB", "combOn"), ("FREQ", "combFreq"), ("RING", "combRing", "combRingNote"), ("AMOUNT", "combAmount")]),
    ("SINK", [("SINK", "sinkOn"), ("CYCLE", "sinkCycle"), ("DEPTH", "sinkDepth"), ("TAIL", "sinkTail", "sinkTailNote")]),
]
hints = {"sync": "Locks grains, movements and LFOs to the tempo and the bar",
         "lfo1Target": "Only for projects from 0.1.0-alpha.1, where an LFO moved a single control. It still works"}
starts = {"lfo1Depth": "+100 %"}   # what a new Nebula sets, instead of the parameter's own default

def number(v, digits=1): return f"{v:.{digits}f}".rstrip("0").rstrip(".") if digits else str(round(v))

def shown(s, v):
    if s["choices"]: return s["choices"][round(v)].upper().replace("D", "D")
    unit, both = s["unit"], s["low"] < 0
    if s["id"] in ("inLevel", "outLevel"): return "silence" if v <= -60 else f"{'+' if v > 0 else ''}{number(v)} dB"
    if s["id"] == "monoLow" and v <= s["low"]: return "OFF"
    if s["id"] == "pan": return "C" if v == 0 else f"{'L' if v < 0 else 'R'} {abs(round(v))}"
    if s["id"] == "density": return "× " + number(v)
    sign = "+" if both and v > 0 else ""
    if unit == "ms": return f"{number(v / 1000, 2)} s" if v >= 1000 else f"{number(v)} ms"
    if unit == "Hz": return f"{number(v / 1000, 2)} kHz" if v >= 1000 else f"{number(v, 2)} Hz"
    if unit == "deg": return f"{round(v)}°"
    return f"{sign}{number(v)}{' ' + unit if unit else ''}"

def reach(s):
    if s["choices"] == ["Off", "On"]: return "Off, on"
    if s["choices"]:
        names = [c.upper() for c in s["choices"]]
        return ", ".join(names) if len(names) <= 6 else f"{len(names)} choices" if s["id"].endswith(("Bank", "Target")) else f"{'0, then ' if names[0] == '0' else ''}{names[names[0] == '0']} to {names[-1]}"
    return f"{shown(s, s['low'])} to {shown(s, s['high'])}"

def row(name, free, note=None):
    s, n = settings[free], settings.get(note)
    twins = " ".join(f'<i data-p="{t}"></i>' for t in ([free.replace("1", "2", 1)] if free.startswith("lfo") else []) + ([note.replace("1", "2", 1)] if note and note.startswith("lfo") else []))
    synced = f'<td data-p="{note}" data-label="In SYNC">{reach(n)}<small>starts at {shown(n, n["start"])}</small></td>' if n else '<td class="same" data-label="In SYNC">The same</td>'
    kind = "switch" if s["choices"] == ["Off", "On"] else "menu" if s["choices"] else "ring"
    centre = ' data-middle="1"' if s["low"] < 0 and not s["choices"] and "Level" not in free and free != "pitch" else ""
    return (f'<tr data-p="{free}" data-kind="{kind}" data-place="{1 if free in starts else s["place"]:.3f}"{centre}><th scope="row">{name}{twins}</th><td>{html.escape(hints.get(free, s["hint"]))}</td>'
            f'<td data-label="Range">{reach(s)}<small>starts at {starts.get(free, shown(s, s["start"]))}</small></td>{synced}<td data-label="LFO">{"Yes" if s["lfo"] else "No"}</td></tr>')

listed = {i for _, rows in groups for r in rows for i in r[1:]}
listed |= {i.replace("1", "2", 1) for i in listed if i.startswith("lfo")}
if missing := settings.keys() - listed:
    sys.exit(f"Give these settings a place in tools/manual/settings.py: {', '.join(sorted(missing))}")

table = "\n".join(f'<tbody><tr class="group"><th colspan="5" scope="rowgroup">{name}</th></tr>\n' + "\n".join(row(*r) for r in rows) + "</tbody>" for name, rows in groups)

shape, bank = settings["lfo1Shape"], settings["lfo1Bank"]
shapes = list(zip(shape["choices"], shape["choiceHints"])) + list(zip(bank["choices"], bank["choiceHints"]))[1:]
shapes = "\n".join(f"<div><dt>{n.upper()}</dt><dd>{html.escape(h)}</dd></div>" for n, h in shapes)

presets = ""
for group in ("Space", "Motion", "Rhythm", "Traces", "Extremes"):
    rows = ""
    for file in sorted((root / "assets/presets/Factory" / group).glob("*.nebula")):
        p = json.loads(file.read_text())
        rows += f'<li data-tags="{" ".join(p.get("tags", []))}"><b>{html.escape(p["name"])}</b> {html.escape(p.get("description", ""))}</li>\n'
    presets += f"<section><h4>{group}</h4><ul>\n{rows}</ul></section>\n"

text = page.read_text()
for mark, new in (("settings", table), ("shapes", shapes), ("presets", presets)):
    text, count = re.subn(rf"(<!-- {mark} -->\n).*?(<!-- /{mark} -->)", lambda m: m[1] + new.rstrip() + "\n" + m[2], text, flags=re.S)
    assert count == 1, mark

text = re.sub(r'(<b class="count">)\d+', rf"\g<1>{presets.count('<li ')}", text)

def sized(m):
    width, height = Image.open(page.parent / m[1]).size
    return f'src="{m[1]}" width="{width}" height="{height}"'
text = re.sub(r'src="(img/[^"]+)"(?: width="\d+" height="\d+")?', sized, text)
page.write_text(text)
