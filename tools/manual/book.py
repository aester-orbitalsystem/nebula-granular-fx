#!/usr/bin/env python3
"""Writes the manual, docs/manual/index.html: the text of every page is here, its drawings are in drawings.py, and the
ranges and the shapes of the LFOs come from the plugin.

Usage: NEBULA_SETTINGS=/tmp/settings.json nebula_plugin_tests -tc="the manual has every setting"
       tools/manual/book.py /tmp/settings.json 0.1.0-alpha.4"""
import html, json, math, re, sys, unicodedata
from pathlib import Path
from drawings import *
from translate import french, table, translate

root = Path(__file__).resolve().parents[2]
plugin = json.loads(Path(sys.argv[1]).read_text())
settings = {s["id"]: s for s in plugin["settings"]}
version = (sys.argv[2] if len(sys.argv) > 2 else re.search(r"project\(\w+ VERSION ([\d.]+)", (root / "CMakeLists.txt").read_text())[1]).replace("-alpha.", " alpha ")

# --- Values as the plugin writes them ---------------------------------------------------------------------------------
def number(v, digits=1): return f"{v:.{digits}f}".rstrip("0").rstrip(".")
def shown(s, v):
    if s["choices"]: return s["choices"][round(v)].upper()
    unit = s["unit"]
    if s["id"] in ("inLevel", "outLevel"): return "silence" if v <= -60 else f"{'+' if v > 0 else ''}{number(v)} dB"
    if s["id"] == "monoLow" and v <= s["low"]: return "OFF"
    if s["id"] == "pan": return "C" if v == 0 else f"{'L' if v < 0 else 'R'} {abs(round(v))}"
    if s["id"] == "sinkDepth": v = 12 * sum(math.log2((m + .0621 + v * g) / (m + .0621 - v * g)) for m, g in ((.34, .044 / 3), (.3502, .044 / 3 * 1.15))) / 2   # Sink::sunk
    if s["id"] == "density": return "× " + number(v)
    if unit == "ms": return f"{number(v / 1000, 2)} s" if v >= 1000 else f"{number(v)} ms"
    if unit == "Hz": return f"{number(v / 1000, 2)} kHz" if v >= 1000 else f"{number(v, 2)} Hz"
    if unit == "deg": return f"{round(v)}°"
    sign = ("+" if v > 0 else "−" if v < 0 else "") if s["low"] < 0 else ""
    return f"{sign}{number(abs(v))}{' ' + unit if unit else ''}"
def reach(i):
    s = settings[i]
    if s["choices"] == ["Off", "On"]: return "on, off"
    if s["choices"]:
        names = [c.upper() for c in s["choices"]]
        if names[0] == "FREE": return f"FREE, {names[1]} to {names[-1]}"
        if names[0].isdigit() and names[-1].isdigit(): return f"{names[0]} to {names[-1]}"
        if names[-1].endswith("BARS") and names[0] != "0": return f"{names[0].removesuffix(' BAR')} to {names[-1]}"
        if len(names) <= 7: return ", ".join(names)
        if i.endswith(("Bank", "Target")): return f"{len(names)} choices"
        return ("0, then " if names[0] == "0" else "") + f"{names[names[0] == '0']} to {names[-1]}"
    if s["low"] == -s["high"] and s["id"] != "pan": return "± " + shown(s, s["high"]).lstrip("+")
    return f"{shown(s, s['low'])} to {shown(s, s['high'])}"

# --- Pages ------------------------------------------------------------------------------------------------------------
pages, places, sections = {}, {}, []
def at(n): return f'<a class="see" href="#p{n}">p. {n}</a>'
def page(n, section, title, intro, body, contents=True):
    if section not in sections: sections.append(section)
    if contents: places.setdefault(section, []).append((title, n))
    side = "right" if n % 2 else "left"
    pages[n] = (f'<section class="page {side}" id="p{n}" style="--at:{96 + 62 * sections.index(section)}px"><span class="edge"></span>\n<h2>{title}</h2>\n'
                + (f'<p class="intro">{intro}</p>\n' if intro else "") + body
                + f'\n<p class="foot"><b>{n}</b><span>{section}</span><a href="#contents">Contents</a></p></section>\n')
def rows(*items):
    """A control on each row: its name, its range, what it does, and two drawings, low and high."""
    out = ""
    for name, where, does, low, high in items:
        disc = f'<span class="n">{name[0]}</span>' if isinstance(name, tuple) else ""
        name = name[1] if isinstance(name, tuple) else name
        out += f'<li><div><h3>{disc}{name}<span class="range">{where}</span></h3><p>{does}</p></div>{figure(*low)}{figure(*high)}</li>\n'
    return f'<ol class="rows">\n{out}</ol>'
def controls(*items):
    return '<dl class="controls">' + "".join(f'<div><dt>{n}<span class="range">{w}</span></dt><dd>{d}</dd></div>\n' for n, w, d in items) + "</dl>"
def steps(*items):
    return '<ol class="steps">' + "".join(f'<li><span class="n">{i}</span><div><h3>{t}</h3><p>{d}</p></div>{pic}</li>\n' for i, (t, d, pic) in enumerate(items, 1)) + "</ol>"
def big(label, body, w=500, h=180, caption=""): return f'<div class="big">{figure(label, body, caption, w, h)}</div>'
def note(title, words): return f'<div class="note"><h3>{title}</h3><p>{words}</p></div>'
def plate(drawing, marks):
    """Numbers on a drawing of the window. Each: number, x and y in thousandths, length of its line from the edge or None."""
    out = ""
    for n, x, y, l in marks:
        if l: out += f'<i class="{"up" if l > 0 else "down"}" style="--x:{x / 10}%;--l:{abs(l) / 10}%"></i>'
        out += f'<span class="n{"" if l is None else " up" if l > 0 else " down"}" style="--x:{x / 10:.2f}%;--y:{y / 10}%">{n}</span>'
    return f'<figure class="plate">{drawing}{out}</figure>'
def key(*items):
    return '<ol class="key">' + "".join(f'<li><span class="n{" wide" if len(str(i)) > 2 else ""}">{i}</span><span><b>{a}</b>{at(p) if p else ""}<br>{b}</span></li>' for i, a, b, p in items) + "</ol>"

# --- Start
def strip(x, name, slots, lit):
    w = box(x, 8, x + 96, 150, 5, 1.2, I if lit else S) + text(x + 48, 142, name, 11, colour=I)
    for i in range(3):
        on = lit and i == 1
        w += f'<rect x="{x + 9}" y="{18 + 30 * i}" width="78" height="22" rx="3" fill="{I if on else "none"}" stroke="{I if on else S}" stroke-width="1.2"/>'
        if i < len(slots): w += text(x + 48, 33 + 30 * i, slots[i], 11, colour=P if lit and i == 1 else I)
    return w
page(4, "Start", "Put Nebula FX on a track", "Nebula FX is an effect. It has no notes of its own: it needs a sound to work on.",
     big("Three tracks of a mixer. Nebula is in the second one's list of effects", strip(40, "Drums", [], False) + strip(152, "Guitar", ["EQ", "Nebula"], True) + strip(264, "Voice", [], False) + strip(376, "Bass", [], False), 512, 158)
     + steps(("Install it", "Close your DAW, run the installer, then open your DAW and rescan your plugins.", ""),
             ("Choose a track that plays something", "A guitar, a voice, a drum loop, a pad.", ""),
             ("Add Nebula to its effects", "Your DAW lists it as Nebula, by ORBITAL SYSTEM.", ""),
             ("Press play", "The nebula in the window wakes up. You are ready.", ""))
     + note("What it needs", "64-bit Windows 10 or later, a DAW that loads VST3 plugins, and a graphics card with OpenGL 3.2 for the picture. It has been tested in FL Studio only."))

mini = lambda label, body: figure(label, body, "", 120, 64)
page(5, "Start", "Your first sound", "Six moves, in this order, while the track plays.",
     steps(("Turn SIZE", "On the left the sound is chopped. On the right it melts.", mini("A ring, turned", dial(60, 34, .75, 25, 5))),
           ("Turn DENSITY up", "A few separate dots become a cloud.", mini("Many grains", line("M4 58H116", 1.4) + grains(*range(20, 110, 11), w=26, floor=58, tall=42))),
           ("Slide MIX to the right", "Until the dry sound is gone. Then back to where you like it.", mini("The MIX line, all the way right", slider(8, 112, 34, .92, 6))),
           ("Press FREEZE in the middle of a note", "It stays. Press again to let time go on.", mini("The FREEZE button", button(41, 14, "freeze", 38))),
           ("Try the presets", f'The arrows beside the name go from one to the next.', mini("The name of a preset between two arrows", line("M18 27l-7 7 7 7M102 27l7 7-7 7", 1.8) + text(60, 39, "Slow Dawn", 14))),
           ("Come back to Init", "It is first in the list, and puts every setting back where it started.", mini("The word Init", text(60, 39, "Init", 16))))
     + note("That is enough to make music with", "The rest of this manual is for the day you wonder what a knob does."))

page(6, "Start", "What a grain is", "A grain is a very short piece of your sound, cut out and faded at both ends.",
     big("The recording of a track", recording(4, 480, 50, 40, I, 4, 1.4) + now(488, 6, 94), 500, 100, "1. Nebula FX keeps recording your track. The upright line is now.")
     + big("One piece of the recording, under a filled shape", recording(4, 480, 50, 40, S, 4, 1.4) + grain(300, 70, 1, 94, 84), 500, 100, "2. It cuts a piece out of the recording. The piece swells and fades, so that it never clicks.")
     + big("Many pieces that overlap", recording(4, 480, 50, 40, S, 4, 1.4) + "".join(grain(x, 70, 1, 94, 84, fill=.6) for x in range(60, 460, 34)), 500, 100, "3. It starts new pieces all the time. Together they make a new sound.")
     + note("Try this", "SIZE at 30 ms, DENSITY at × 1, MIX all the way right, on a held chord. Now turn SIZE very slowly to the other end. You have just heard most of what granular means."))

page(7, "Start", "Setting a value", "The same moves work on every ring of the plugin.",
     big("A ring, dragged up or down, with its number in the middle", dial(110, 82, .6, 56, 9, mark="350 ms") + arrow(196, 78, 196, 30) + arrow(196, 86, 196, 134) + text(214, 56, "more", 14, "start", 400) + text(214, 118, "less", 14, "start", 400)
         + dial(380, 82, .6, 56, 9) + box(340, 66, 420, 98, 3, 1.4) + text(376, 88, "350", 18) + line("M396 73V91", 1.4), 500, 158)
     + controls(("Drag up or down", "", "Only the height counts, not the circle."), ("Shift while dragging", "", "4.5 times finer."), ("Mouse wheel", "", "One small step, or one note length in SYNC."),
                ("Double-click", "", "Back to the starting value."), ("Click the number", "", "Type a value, then Enter. Escape keeps the old one."), ("Right-click", "", "Links the control to an LFO, and shows what your DAW offers for it."),
                ("Tab and arrows", "", "Everything works from the keyboard too."))
     + note("Type it the way you think of it", "<kbd>350</kbd>, <kbd>350 ms</kbd> or <kbd>0,35 s</kbd>. <kbd>-6 dB</kbd>. <kbd>L 30</kbd> for PAN. In SYNC, <kbd>1/8T</kbd>, <kbd>1/8.</kbd> or <kbd>2 bars</kbd>. Nonsense changes nothing."))

# --- MAIN
marks = [(1, 36, 0, 40), (2, 444, 0, 42), (3, 610, 0, 46), (4, 689, 0, 46), (5, 844, 0, 46), (6, 964, 0, 40), (7, 430, 330, None)] + [(8 + i, px(240 * (i + 1)), 672, None) for i in range(5)]
marks += [(13, px(52), 1000, -22), (14, px(146), 1000, -22), (15, px(240), 1000, -22), (16, 529, 1000, -88), (17, px(1388), 1000, -22)]
page(8, "MAIN", "The MAIN view", "Everything you need to play is on this first view.",
     plate(main_view(), marks) + key((1, "Logo and name", "Version, updates, help.", 34), (2, "Preset", "All the presets, by name.", 32), (3, "SAVE", "Keeps your sound as a preset.", 33), (4, "SYNC", "Grains on the song’s grid.", 13),
         (5, "MAIN, ADV, FX", "The three views.", 14), (6, "Settings", "Size and drawing quality.", 11), (7, "The nebula", "Your sound, drawn as it plays.", 11), ("8–12", "The five rings", "What shapes the grains.", 9),
         (13, "PANIC", "Quiets it all. Settings stay.", 10), (14, "FREEZE", "Stops time for the grains.", 12), (15, "RANDOM", "A throw of the die, a new sound.", 32), (16, "MIX", "Dry sound to processed.", 10), (17, "BYPASS", "Your track, untouched.", 10)))

under = recording() + floor()
def back(x): return under + grain(x, 34) + now() + (arrow(190, 9, x + 3, 9) if x < 150 else "")
def tone(n): return floor(B) + curve(lambda t: B - 24 * sin(2 * pi * n * t))
def scattered(): return floor() + "".join(grain(x, w, h) for x, w, h in ((22, 30, .6), (58, 44, 1), (74, 22, .45), (121, 36, .85), (136, 54, .55), (181, 26, 1)))
even = lambda **how: floor() + grains(20, 60, 100, 140, 180, **how)
page(9, "MAIN", "The five rings", "In these drawings, each filled shape is one grain, and the thin lines are the recording.",
     rows(((8, "SIZE"), reach("size"), "How long each grain lasts. Short grains chop the sound. Long ones keep the melody and blur it.",
           ("Four narrow grains", under + grains(28, 76, 124, 172, w=13), "Low: chopped"), ("Four wide grains", under + grains(34, 78, 122, 166, w=64), "High: melted")),
          ((9, "DENSITY"), reach("density"), "How many grains sound at once. Below 1 there are holes between them. Near the top so much matter gathers that it starts to weigh something.",
           ("Two grains with a gap between them", under + grains(52, 148), "Low: separate dots"), ("Many grains that overlap", under + grains(*range(20, 190, 16)), "High: a cloud")),
          ((10, "POSITION"), reach("position"), "How far back in the recording the grains are taken. The upright line is now.",
           ("A grain close to the present", back(170), "Low: with your playing"), ("A grain far back", back(40), "High: like an echo")),
          ((11, "PITCH"), reach("pitch").replace("st", "semitones"), "Moves the whole processed sound. The dry sound under MIX stays where it is. Away from 0, Nebula is 270 ms late, and your DAW makes up for it.",
           ("A slow wave", tone(3), "Low: an octave down"), ("A fast wave", tone(12), "High: an octave up")),
          ((12, "TEXTURE"), reach("texture"), "Disorder, in one knob: uneven grains, scattered in time and from left to right. It adds to SPREAD, JITTER and RANGE in ADV.",
           ("Even grains", even(h=.8), "Low: in line"), ("Uneven grains", scattered(), "High: scattered"))))

def path(y, on): return line(f"M60 {y}H190", 2, I if on else S) + line(f"M310 {y}H440", 2, I if on else S)
def flow(bypassed):
    w = text(28, 45, "track", 14, "middle", 400) + text(472, 45, "out", 14, "middle", 400)
    if bypassed: return w + f'<rect x="190" y="14" width="120" height="50" rx="6" fill="none" stroke="{S}" stroke-width="1.6" stroke-dasharray="4 5"/>' + text(250, 45, "Nebula", 15, colour=S) + arrow(60, 40, 180, 40) + line("M180 40C200 40 190 78 212 78H288C310 78 300 40 320 40", 1.5) + arrow(320, 40, 444, 40)
    return w + box(190, 14, 310, 64, 6, 1.6) + text(250, 45, "Nebula", 15) + arrow(60, 40, 184, 40) + arrow(316, 40, 444, 40)
def mixed(part): return recording(2, 100, 42, 30, I if part < 1 else S, 4, 1.4) + floor(74, 104, 200) + "".join(grain(x, 34, 1, 74, 60, fill=.15 if part == 0 else .75) for x in (122, 142, 162, 182)) + slider(4, 196, 92, part, 5)
page(10, "MAIN", "MIX, PANIC and BYPASS", "Three ways to decide how much of Nebula FX you hear.",
     f'<h3 class="part">MIX<span class="range">{reach("mix")}</span></h3><p>From the dry sound to the processed sound. Halfway is as loud as the ends.</p>'
     + '<div class="three">' + figure("Only the recording", mixed(0), "Left: your track", 200, 98) + figure("The recording and the grains", mixed(.5), "Middle: both", 200, 98) + figure("Only the grains", mixed(1), "Right: only the grains", 200, 98) + "</div>"
     + f'<div class="withicon">{figure("The PANIC button", button(4, 4, "panic", 44), "", 52, 52)}<div><h3>PANIC</h3><p>For when it all runs away, whatever mood it is in. Nebula FX goes quiet at once, forgets what it recorded and lets go of FREEZE. No setting moves, and the dry sound goes on.</p></div></div>'
     + f'<div class="withicon">{figure("The BYPASS button", button(4, 4, "bypass", 44), "", 52, 52)}<div><h3>BYPASS</h3><p>Lets the track through as it came in, and dims the window. Nebula FX goes on listening, so it comes back in the middle of its sound. Your DAW’s own bypass is the same switch, and it can be automated.</p></div></div>'
     + big("With BYPASS off, the track goes through Nebula", flow(False), 500, 84, "BYPASS off") + big("With BYPASS on, the track goes around Nebula", flow(True), 500, 84, "BYPASS on"))

gear = box(1, 1, 190, 226, 6, 1.4) + text(14, 24, "WINDOW SIZE", 11, "start") + "".join(text(14, 46 + 20 * i, t, 13, "start", 400) for i, t in enumerate(("75 %", "100 %", "125 %", "150 %"))) + line("M12 118H178", 1.2, S) \
     + text(14, 138, "NEBULA, 60 FRAMES/S", 11, "start") + f'<rect x="8" y="146" width="174" height="22" rx="4" fill="{S}" fill-opacity=".45"/>' + "".join(text(14, 162 + 24 * i, t, 13, "start", 400) for i, t in enumerate(("Full", "Light", "Off")))
page(11, "MAIN", "The nebula and the window", "The nebula is not a film. Each grain that starts gives it light, and the sound moves its gas. The left is the past, the right is now.",
     "<p>Without sound the nebula rests, dimmer and slower. It is a light sleeper, and does not like to be rushed.</p>"
     "<p>Its colours run from blue to violet to pink, most days. And once a sound is good, take your hands off for a moment, stay in MAIN and just look. It is there for that as well.</p>"
     + '<div class="four">' + figure("Small patches", "".join(cloud(x, y, .13) for x, y in ((0, 6), (58, 28), (100, 2), (6, 46), (102, 44))), "SIZE sets how large its shapes are.", 200, 90)
     + figure("A dense drawing", "".join(cloud(-26 + 3.6 * i, -4 + 1.5 * i, .33 - .02 * i) for i in range(8)), "DENSITY, how much gas there is.", 200, 90)
     + figure("A cloud on the left", cloud(-20, 10, .24) + now(192, 8, 82) + arrow(184, 80, 60, 80), "POSITION, how far to the left it gathers.", 200, 90)
     + figure("A torn cloud", "".join(line(f"M{20 + 11 * i} {45 + 22 * sin(i * 2.4):.0f}c8 {-14 + 5 * (i % 4)} 16 {12 - 6 * (i % 3)} 26 {-8 + 5 * (i % 5)}", 1.4, S) for i in range(14)), "TEXTURE, how torn it is.", 200, 90) + "</div>"
     + f'<div class="beside">{figure("The settings menu", gear, "", 192, 228)}<div><h3>Settings</h3><p><b>Window size</b> goes from 75 to 150 %. You can also pull the window’s corner.</p><p><b>Nebula</b> chooses how it is drawn: Full, Light for a modest graphics card, or Off. The sound is the same in all three.</p><p>Both are saved with the project.</p></div></div>')

# --- Time
def held(): return recording(4, 480, 50, 36, S, 4, 1.4) + now(488, 6, 94) + line("M180 6V94", 2) + "".join(grain(180 + d, 46, 1, 94, 80, fill=.45) for d in (-5, 0, 5))
def looped(): return recording(4, 480, 50, 36, S, 4, 1.4) + now(488, 6, 94) + f'<rect x="120" y="8" width="150" height="86" fill="{Y}" fill-opacity=".4"/>' + line("M120 6V94M270 6V94", 2) + arrow(270, 6, 126, 6)
page(12, "Time", "FREEZE", "Stops time for the grains, while Nebula FX goes on recording what you play. When you let go, it returns to the live sound.",
     big("Grains taken again and again at one place of the recording", held(), 500, 100, "<b>HOLD</b> keeps the instant you hear when you press: one held note, a chord that never ends.")
     + big("One bar of the recording, played in a loop", looped(), 500, 100, "<b>LOOP BAR</b> repeats what has just played, with every knob and algorithm still working on it.")
     + "<p>The button is in MAIN. Its three menus are in ADV, in the POSITION panel.</p>"
     + controls(("FREEZE", reach("freezeMode"), "What the button does, as above."), ("START", reach("freezeStart"), "FREE acts at once. With a note length, the press and the release wait for the next line of the song, so you can be a little early. It works without SYNC."),
                ("LENGTH", reach("freezeLength"), "How much LOOP BAR repeats. A longer one, chosen while frozen, is taken at the next press."))
     + note("Try this", "LOOP BAR, START on 1 BAR, on a drum loop. Press FREEZE in the last beat of a bar and the loop falls in place. Then turn POSITION and SIZE while it repeats."))

grid = lambda: line("".join(f"M{4 + 61.5 * i} 6V94" for i in range(9)), 1.2, S)
lengths = "".join(f"<tr><th scope='row'>{n}</th>" + "".join(f"<td>{number(60000 / 120 * 4 * f * k, 1)} ms</td>" for k in (1, 1.5, 2 / 3)) + "</tr>" for n, f in (("1/4", .25), ("1/8", .125), ("1/16", .0625), ("1/32", .03125)))
page(13, "Time", "SYNC", "One click in the header, and grains start on the song’s grid. Times in ms and Hz become notes and bars.",
     big("Grains that start anywhere", grid() + line("M0 94H500", 1.5) + "".join(grain(x, 44, .9, 94, 70) for x in (31, 78, 112, 171, 205, 262, 301, 372, 409, 462)), 500, 98, "SYNC off")
     + big("Grains that start on each line of the grid", grid() + line("M0 94H500", 1.5) + "".join(grain(26 + 61.5 * i, 44, .9, 94, 70) for i in range(8)), 500, 98, "SYNC on, DENSITY 1/8, SIZE shorter than that")
     + "<p>In SYNC, DENSITY is the time from one grain to the next. Make SIZE shorter than DENSITY and there is silence between grains, which is where rhythm comes from. Every control keeps two values, one for each world, so switching never loses a setting.</p>"
     + f"<table class='small'><thead><tr><th scope='col'>At 120 BPM</th><th scope='col'>Straight</th><th scope='col'>Dotted, D</th><th scope='col'>Triplet, T</th></tr></thead><tbody>{lengths}</tbody></table>"
     + "<ul><li>Grains stay on the grid through loops, jumps and changes of tempo. With the song stopped, the grid goes on at the last tempo.</li>"
     "<li>TEXTURE and RANGE jump back by whole steps of DENSITY, so the rhythm holds however wild they get.</li><li>A SIZE or POSITION too long for the recording is halved until it fits.</li><li>With PITCH away from 0, the rhythm stays exact: your DAW makes up for the delay.</li></ul>")

# --- ADV
page(14, "ADV", "The ADV view", "The same sound as in MAIN, with everything that MAIN keeps simple.",
     plate(adv_view(), [(1, 84, 171, None), (2, 525.6, 171, None), (3, 84, 549, None), (4, 378, 549, None), (5, 673, 549, None), (6, px(52), 460, None), (7, px(1388), 460, None)])
     + key((1, "GRAIN ENGINE", "How each grain is made.", 15), (2, "POSITION", "Where grains come from.", 16), (3, "ALGORITHM", "How they behave together.", 18), (4, "MODULATION", "The two LFOs.", 24), (5, "SPATIAL", "Their place in the stereo field.", 17), ("6, 7", "IN and OUT", "The levels.", 17))
     + "<p>In ADV and FX, one line at the top of the window says what the control under your mouse does.</p>"
     + note("The gold arc", "TEXTURE, in MAIN, raises three settings of ADV at once: SPREAD, JITTER and RANGE. On each, the gold arc shows what TEXTURE adds to your setting. With TEXTURE at 0, only your settings count."))

def field(spots): return line("M100 78L12 14M100 78L188 14M100 78V8", 1.2, S) + dot(100, 78, 4.5) + "".join(dot(x, y, 6, Y, f' stroke="{I}" stroke-width="1.2"') for x, y in spots) + text(8, 80, "L", 12) + text(192, 80, "R", 12)
def ways(part):
    w = under
    for i, x in enumerate((25, 63, 100, 138, 175)):
        back_ = i < part
        w += grain(x, 34) + (arrow(x + 9, 62, x - 9, 62, size=5) if back_ else arrow(x - 9, 62, x + 9, 62, size=5))
    return w
page(15, "ADV", "Grain engine", "How each grain is made. SIZE and DENSITY are the ones from MAIN.",
     rows(("SHAPE", reach("shape"), "How a grain comes and goes. To the left it swells, like a bow. To the right it strikes, like a pick. At 0 it does neither.",
           ("Grains that swell slowly and stop", floor() + grains(36, 100, 164, w=58, lean=.8), "Left: a bow"), ("Grains that strike and fade", floor() + grains(36, 100, 164, w=58, lean=-.8), "Right: a pick")),
          ("SPREAD", reach("spread"), "Throws the grains to different places from left to right.", ("Grains in the centre", field(((100, 22), (100, 38), (100, 54))), "Low: all in front"), ("Grains all around", field(((40, 26), (72, 42), (100, 20), (132, 46), (164, 24))), "High: everywhere")),
          ("JITTER", reach("jitter"), "Makes lengths, levels and starts uneven, so the cloud breathes instead of ticking. In SYNC the starts stay on the grid.", ("Even grains", even(h=.8), "Low: a machine"), ("Uneven grains", scattered(), "High: a crowd")),
          ("REVERSE", reach("reverse"), "The share of grains that play backwards. A little is strange, half is a dream, all of it is another instrument.", ("Five grains, all forwards", ways(0), "Low: forwards"), ("Five grains, three of them backwards", ways(3), "60 %: more than half go back"))))

def reaching(x0, x1): return under + f'<rect x="{x0}" y="10" width="{x1 - x0}" height="66" fill="{Y}" fill-opacity=".25"/>' + now()
def echoes(n): return floor() + "".join(grain(24 + 34 * i, 28, .95 * .78 ** i, fill=.75 - .1 * i) for i in range(n))
page(16, "ADV", "Position", f"Where grains are taken from. The FREEZE menus of this panel are on page 12.",
     rows(("RANGE", reach("range"), "Lets grains choose from a wider stretch of the past, beyond POSITION.", ("Grains from one place", under + grain(150, 30, fill=.6) + grain(154, 30, fill=.6) + now(), "Low: one place"), ("Grains from many places", reaching(20, 165) + grains(36, 74, 98, 140, 156, w=26) + now(), "High: anywhere in there")),
          ("ROAM", reach("roam"), "The place being read wanders slowly by itself, by up to 2 s, or a bar in SYNC.", ("A place that stays", under + now() + grain(130, 30), "Low: it stays"), ("A place that wanders", under + now() + grain(130, 30, fill=.35) + grain(62, 30) + curve(lambda t: 14 + 5 * sin(9 * t), 62, 130, 1.4), "High: it walks")),
          ("STRETCH", reach("stretch"), "Slows the sound down without lowering it. The song does not wait, so Nebula FX falls behind, then returns to the present.", ("Reading as fast as the song", floor() + line("M4 76L196 8", 2), "Low: with the song"), ("Reading slower than the song", floor() + line("M4 76L196 8", 1.3, S) + line("M4 76L66 66V54L130 45V31L196 21", 2), "High: behind, then back")),
          ("RETURN", reach("stretchTime"), "How long STRETCH waits before it comes back. Long for a slow pull, short for a stammer.", ("Many short returns", floor() + line("M4 76L196 8", 1.3, S) + through([(4 + 32 * i + d, 76 - 11.4 * i - e) for i in range(6) for d, e in ((0, 0), (32, 4))], 2), "Short"), ("One long return", floor() + line("M4 76L196 8", 1.3, S) + line("M4 76L100 66V42L196 32", 2), "Long")),
          ("MEMORY", reach("memory"), "Records the grains again, on top of what you play. Each pass is softer, darker and more diffuse. It waits while FREEZE is on.", ("One grain", echoes(1), "Low: once"), ("A grain and its fading repeats", echoes(6), "High: again and again"))))

def width(a): return dot(100, 78, 4.5) + f'<path d="M100 78L{100 - a} 14H{100 + a}Z" fill="{Y}" fill-opacity=".6" stroke="{I}" stroke-width="1.3"/>' + text(8, 80, "L", 12) + text(192, 80, "R", 12)
def lean(a): return dot(100, 78, 4.5) + f'<path d="M100 78L{a - 34} 14H{a + 34}Z" fill="{Y}" fill-opacity=".6" stroke="{I}" stroke-width="1.3"/>' + text(8, 80, "L", 12) + text(192, 80, "R", 12)
def mono(x): return floor() + f'<path d="M0 45H{x}V12H200V76H{x}V47H0Z" fill="{Y}" fill-opacity=".6" stroke="{I}" stroke-width="1.3"/>'
def clean(on): return (recording(2, 72, 44, 30, I) + line("M72 8V78", 1.4) if on else "") + floor() + grains(*(range(92, 190, 18) if on else range(20, 190, 18)), w=34)
page(17, "ADV", "Spatial, IN and OUT", "The place of the grains in the stereo field. The first three only work on the processed sound.",
     rows(("WIDTH", reach("width"), "From mono, at 0, to extra wide, at 200 %.", ("A narrow beam", width(8), "Low: mono"), ("A wide beam", width(82), "High: wide")),
          ("PAN", reach("pan"), "Leans the processed sound to one side. The other side folds into it, so nothing is lost.", ("A beam to the left", lean(44), "Left"), ("A beam to the right", lean(156), "Right")),
          ("MONO LOW", reach("monoLow"), "Keeps everything below this frequency in the centre, where bass belongs. It starts at 40 Hz.", ("A thin line at the lows, wide above", mono(40), "Low: only the deepest bass"), ("A thin line far up", mono(120), "High: more in the centre")),
          ("CLEAN LOW", reach("cleanLow"), "Click the name, and the lows pass exactly as they came in, whatever MIX says. Drag the frequency beside it, or click it to type. Made for kick and bass. No preset touches it.", ("Grains everywhere", clean(False), "Off"), ("The recording in the lows, grains above", clean(True), "On: untouched lows")))
     + controls(("IN", reach("inLevel"), "The level before Nebula FX records, for the dry sound too."), ("OUT", reach("outLevel"), "The level after MIX. A limiter keeps the output from clipping when you push it. It costs 3 ms, which your DAW makes up for.")))

# --- Algorithms
kinds = (("DRIFT", drift, 19, "Time stretches and tightens, while the pitch stays still."), ("ORBIT", lambda: orbit(250, 92, 1.55), 20, "Three satellites circle in front of you, each with its own moment."),
         ("HALO", halo, 21, "A long, soft glow opens around every note."), ("TIDE", tide, 22, "A wave rolls through the sound, from the lows to the highs."), ("AFTERIMAGE", afterimage, 23, "The loudest moments leave images that fade one by one."))
page(18, "Algorithms", "Choosing one", "Without an algorithm, grains go their own way. With one, they behave together.",
     '<ol class="kinds">' + "".join(f'<li>{figure(n + ", drawn", d(), "", 500, 182)}<div><h3><a href="#p{p}">{n}</a>{at(p)}</h3><p>{l}</p></div></li>' for n, d, p, l in kinds) + "</ol>"
     + "<p>Choose it in ADV, in the ALGORITHM panel. Only one works at a time, and each keeps its settings while you try the others. OFF is a choice too.</p>")
c = lambda name, i, does, note_="": (name, reach(i) + (f"<br>{reach(note_)} in SYNC" if note_ else ""), does)
page(19, "Algorithms", "DRIFT", kinds[0][3], big("Four currents that go into the past and come back, a grain on each", drift(), 500, 182, "Grains ride on four currents. Each one glides into the past and comes back, so the sound is pulled like elastic.")
     + controls(c("REACH", "driftReach", "How far beyond POSITION the currents go. At 0, DRIFT does nothing."), c("RATE", "driftRate", "How fast they go there and back."), c("WANDER", "driftWander", "How far the four move apart. At 0 they travel together."), c("REVERSE", "driftReverse", "Grains play backwards while their current moves into the past.")), False)
page(20, "Algorithms", "ORBIT", kinds[1][3], big("Three satellites on three orbits", orbit(250, 92, 1.55), 500, 182, "The inner one plays the present, the next a little later, the outer later still. When one is far away it is softer and darker.")
     + controls(c("RADIUS", "orbitRadius", "How wide and how far away they circle."), c("RATE", "orbitRate", "How fast the outer one turns."), c("GAP", "orbitGap", "The time between one satellite and the next."),
                c("RESONANCE", "orbitResonance", "Their speeds, compared. At 1:1:1 they keep their places. At 1:2:4 the inner ones hurry. At 2:3:4 they meet again every two turns."), c("PLAY", "orbitPlay", "Only in SYNC. 3-3-2 has them play in turn, starting again with every bar. ALL 3 has them play together.")), False)
page(21, "Algorithms", "HALO", kinds[2][3], big("Five notes with a glow around each", halo(), 500, 182, "HALO listens to which frequencies are there and plays them again without any attack. Nothing is added above or below: it is your sound, lit from behind.")
     + controls(c("GLOW", "haloGlow", "From the grains alone to the halo alone."), c("DIFFUSE", "haloDiffuse", "Blurs each note into its neighbours, by up to about two semitones each side."), c("BLOOM", "haloBloom", "How long the halo takes to die away."), c("TINT", "haloTint", "Darker to the left, brighter to the right.")), False)
page(22, "Algorithms", "TIDE", kinds[3][3], big("A crest that travels from the lows to the highs", tide(), 500, 182, "Lows, mids and highs no longer happen at the same moment. The crest of the wave holds them back, one after the other.")
     + controls(c("FLOW", "tideFlow", "How far the crest holds the sound back."), c("RATE", "tideRate", "How fast the wave travels."), c("SWELL", "tideSwell", "How much the crest gets louder and the trough softer."), c("WAVES", "tideWaves", "How many waves fit between the lows and the highs."))
     + note("To stay on time", "TIDE needs about a tenth of a second to see the sound. Keep POSITION above 96 ms if it has to be on time."), False)
page(23, "Algorithms", "AFTERIMAGE", kinds[4][3], big("A shape and its fainter and fainter copies", afterimage(), 500, 182, "Close your eyes after a flash and it is still there. Up to eight images stay, each in its own place. They step back while you play and come forward when you stop.")
     + controls(c("EXPOSE", "afterExpose", "How strong the images are."), c("RATE", "afterRate", "How often a new one is taken."), c("LINGER", "afterLinger", "How long they stay. Some always leave sooner than others."), c("BLUR", "afterBlur", "How much they darken and dissolve with age.")), False)
places["Algorithms"].append(("DRIFT, ORBIT, HALO, TIDE, AFTERIMAGE", 19))

# --- LFOs
def linked(two=False):
    at_ = lambda t, r: (95 + r * sin((t - .5) * 1.5 * pi), 72 - r * cos((t - .5) * 1.5 * pi))
    (ax, ay), (bx, by) = at_(.45, 52), at_(.8, 52)
    return dial(95, 72, .45, 40, 7) + line(f"M{ax:.1f} {ay:.1f}A52 52 0 0 1 {bx:.1f} {by:.1f}", 3) + f'<circle cx="{bx:.1f}" cy="{by:.1f}" r="9" fill="{Y}" stroke="{I}" stroke-width="1.2"/>' + text(round(bx, 1), round(by + 4, 1), "1", 11, weight=700)
tabs = box(4, 50, 90, 76, 4, 1.4) + text(47, 67, "LFO 1", 12) + box(90, 50, 176, 76, 4, 1.4, S) + text(133, 67, "LFO 2", 12)
page(24, "LFOs", "Making a control move", "An LFO turns knobs for you, over and over. There are two, in ADV, and each can move as many controls as you like.",
     '<div class="three steps3">'
     + figure("LFO 1, dragged from its tab to a ring", box(4, 6, 68, 30, 4, 1.4) + text(36, 22, "LFO 1", 12) + dial(140, 86, .45, 36, 6) + line("M70 26C110 26 128 40 136 74", 1.5, I, ' stroke-dasharray="4 4"') + line("M129 68L137 77L141 66", 1.5), "<span class='n'>1</span> Drag LFO 1 or LFO 2 from its tab onto a control. To reach another view, hold it over MAIN, ADV or FX on the way.", 190, 136)
     + figure("A numbered dot at the end of an arc", linked() + arrow(172, 62, 172, 30) + arrow(172, 72, 172, 104), "<span class='n'>2</span> Drag the numbered dot up or down to set how far the control moves. Below zero it goes the other way.", 190, 136)
     + figure("A ring without a link", dial(95, 72, .45, 40, 7), "<span class='n'>3</span> Double-click the dot to remove the link.", 190, 136) + "</div>"
     + controls(("LFO 1 and LFO 2", "", "The first is pink, outside the ring. The second is blue, inside it. With both on one control, their movements add up."), ("The small light", "", "It runs along the arc and shows where the LFO is at this instant."),
                ("The list of links", "", "The number of knobs, at the top right of the panel, opens it. Drag a bar to change a link, click the cross to remove it."), ("What stays still", "", "PITCH, IN, OUT, CYCLE, CLEAN LOW, the menus and switches, and the LFOs’ own settings. The tables from page 37 say which controls can move."))
     + note("Try this", "FLOAT at 0.1 Hz on POSITION, 30 %, and the same LFO on TINT with HALO. Nothing seems to move, and yet nothing stays the same."))
v, bent = plugin["shapes"], plugin["bent"]
sine = lambda n, tall=28, phase=0: floor(42) + curve(lambda t: 42 - tall * sin(2 * pi * (n * t + phase)), 2, 198)
zero = floor(42).replace(I, S)
page(25, "LFOs", "Shaping the movement", "Six controls, in the MODULATION panel of ADV. Each LFO has its own.",
     rows(("RATE", reach("lfo1Rate"), "How fast the cycle goes by, or in SYNC how long it is, in notes.", ("A slow wave", zero + curve(lambda t: 42 - 28 * sin(2 * pi * t), 2, 198), "Low: slow"), ("A fast wave", zero + curve(lambda t: 42 - 28 * sin(14 * pi * t), 2, 198), "High: fast")),
          ("DEPTH", reach("lfo1Depth"), "Scales everything this LFO moves. Below zero, all of it goes the other way. It can be automated.", ("A shallow wave", zero + curve(lambda t: 42 - 7 * sin(4 * pi * t), 2, 198), "Near 0: barely"), ("A deep wave", zero + curve(lambda t: 42 - 30 * sin(4 * pi * t), 2, 198), "+100 %: all the way")),
          ("LEAN", reach("lfo1Lean"), "Moves the middle of the cycle earlier or later.", ("A wave that leans to the left", zero + values(bent["leanLow"]), "Left: early"), ("A wave that leans to the right", zero + values(bent["leanHigh"]), "Right: late")),
          ("SMOOTH", reach("lfo1Smooth"), "Rounds the corners off.", ("Sharp steps", zero + values(bent["smoothLow"]), "Low: as drawn"), ("The same steps, rounded", zero + values(bent["smoothHigh"]), "High: soft")),
          ("START", reach("lfo1Phase"), "Where in the cycle the shape begins. A living shape takes another passage.", ("A wave that starts at its middle", zero + curve(lambda t: 42 - 28 * sin(3 * pi * t), 2, 198), "0°"), ("A wave that starts at its top", zero + curve(lambda t: 42 - 28 * sin(3 * pi * t + pi / 2), 2, 198), "90°")),
          ("FLARE", reach("lfo1Wild"), "Takes the place of LEAN on the three living shapes, FLOAT, CHAOS and LEAPS.", ("A calm path", zero + values(bent["wildLow"]), "Low: calm star"), ("A restless path", zero + values(bent["wildHigh"]), "High: solar flare"))))
one, bank = settings["lfo1Shape"], settings["lfo1Bank"]
names = list(zip(one["choices"], one["choiceHints"])) + list(zip(bank["choices"], bank["choiceHints"]))[1:]
assert len(names) == len(v), "The bank and its drawings differ"
shape = lambda i: f'<li>{figure(names[i][0] + ", drawn", values(v[i], 2, 108, 20, 15, 1.6), "", 110, 40)}<b>{names[i][0].upper()}</b><span>{html.escape(names[i][1])}</span></li>'
page(26, "LFOs", "The LFO bank", "Click the shape’s name or its drawing to open the bank. It stays open while you try. A double-click chooses one and closes it.",
     '<ol class="shapes">' + "".join(shape(i) for i in range(21)) + '<li class="living"><h3>The living ones</h3><p>These never repeat a cycle. Yet the same place in the song always gives the same movement, so your export sounds like what you heard.</p></li>' + "".join(shape(i) for i in range(21, 24)) + "</ol>")

# --- FX
page(27, "FX", "The FX view", "Six effects that come after the grains, the algorithm and PITCH. The sound goes through them from left to right.",
     plate(fx_view(), [(1, 84, 549, None), (2, 378, 549, None), (3, px(1197), 545, None), (4, px(1303), 545, None), (5, 874, 0, 150)])
     + key((1, "RECAST", "The notes, in another matter.", 28), (2, "SPECTRAL", "SIFT, SMEAR and AURORA.", 29), (3, "COMB", "A tuned string.", 30), (4, "SINK", "A pitch that sinks and returns.", 31), (5, "LFO 1 and LFO 2", "Drag them from here too.", 24))
     + "<ul><li>Each effect has its own switch. All are off in a new Nebula FX, and its knobs wait for the switch.</li><li>The dry sound never goes through them.</li><li>SPECTRAL is always open. Of the others, one is open and the rest wait as narrow panels: click one to open it.</li><li>A dot beside FX, seen from the other views, means that at least one effect is on.</li></ul>")
organ = lambda t: 42 - 13 * (sin(6 * pi * t) + .7 * sin(12 * pi * t) + .5 * sin(18 * pi * t))
page(28, "FX", "RECAST", "Plays the notes of the sound again, in another matter.",
     '<div class="four row">' + figure("A round wave", tone(3), "SINE: soft and dark") + figure("A fuller wave", floor(42) + curve(organ), "ORGAN: round and full") + figure("A wave with teeth", floor(46) + line("M0 46L33 20V72L100 20V72L167 20V72L200 46", 1.8), "SAW: rich, slightly rough") + figure("A wave with flat tops", floor(46) + line("M0 46V20H33V72H67V20H100V72H133V20H167V72H200V46", 1.8), "SQUARE: hollow and woody") + "</div>"
     + controls(c("MATTER", "recastMatter", "What the notes are made of, as above."), c("AMOUNT", "recastAmount", "From the original sound to the new one."), c("NOTES", "recastNotes", "How many can play at the same time."), c("BRIGHT", "recastBright", "How bright the new matter is."), c("SCALE", "recastScale", "Moves each note to the nearest one of a scale. ALL NOTES is every semitone."), c("KEY", "recastKey", "The note that the scale begins on."), c("RETUNE", "recastRetune", "How long a note takes to glide to its place. At zero, it jumps.")), False)
bars = lambda f, cut=None: floor() + "".join(line(f"M{x} 76V{76 - f(i):.0f}", 5, S if cut and f(i) < cut else I) for i, x in enumerate(range(8, 198, 12))) + (line(f"M0 {76 - cut}H200", 1.2, I, ' stroke-dasharray="4 4"') if cut else "")
tall = lambda i: 10 + 54 * abs(sin(i * 2.3 + .6)) * (1 - i * .025)
page(29, "FX", "SIFT, SMEAR and AURORA", "Three effects that work on frequencies, in the SPECTRAL panel. Its picture shows them over the last 3.5 seconds, lows at the bottom.",
     '<div class="fx3">' + f'<section><h3>SIFT</h3><p>Cuts every frequency that is too quiet, and leaves the rest alone.</p><div class="two">{figure("Frequencies, loud and quiet", bars(tall), "Before")}{figure("Only the loud ones are left", bars(tall, 34), "After: the grey is gone")}</div>'
     + controls(c("AMOUNT", "siftAmount", "How loud a frequency must be to get through."), c("TILT", "siftTilt", "What gets through first: lows on the left, highs on the right."), c("FFT", "siftSize", "512 is the quickest and blurred, 1024 has a rough lofi edge, 4096 is clear with soft attacks.")) + "</section>"
     + f'<section><h3>SMEAR</h3><p>Melts the attacks, so that the notes flow into a pad.</p><div class="two">{figure("Three sharp attacks", floor() + "".join(curve(lambda t: 76 - 60 * math.exp(-5 * t), x, x + 60, 1.8) + line(f"M{x} 76V16", 1.8) for x in (6, 70, 134)), "Before")}{figure("Three round swells that touch", floor() + curve(lambda t: 48 - 10 * sin(6 * pi * t - 1.2)), "After")}</div>'
     + controls(c("AMOUNT", "smearAmount", "How far the attacks melt away."), c("LENGTH", "smearLength", "How long each note is spread out.")) + "</section>"
     + f'<section><h3>AURORA</h3><p>Gives each frequency its own place from left to right. Best with headphones.</p><div class="two">{figure("Frequencies in the centre", field(((100, 60), (100, 46), (100, 32), (100, 18))), "Before")}{figure("Highs to the sides, lows in the centre", field(((100, 60), (76, 44), (132, 36), (44, 24), (160, 22))), "After: the lows stay")}</div>'
     + controls(c("WIDTH", "auroraWidth", "How far each one leaves the centre."), c("RATE", "auroraRate", "How fast they travel. At 0 they keep their places.")) + "</section></div>", False)
teeth = line("M0 160H500", 1.5) + "".join(line(f"M{40 + 58 * i} 160V{160 - 130 * .84 ** i:.0f}", 3) + curve(lambda t, i=i: 160 - 120 * .84 ** i * math.exp(-((t - .5) * 7) ** 2), 12 + 58 * i, 68 + 58 * i, 1.2, S) for i in range(8))
# From A at 440 Hz, the three lowest notes of each name that are easy to tune to.
tones = "".join(f'<tr><th scope="row">{n}</th>' + "".join(f"<td>{number(55 * 2 ** (k + s / 12))} Hz</td>" for k in range(3)) + "</tr>" for n, s in zip("ACDEFG", (0, 3, 5, 7, 8, 10)))
page(30, "FX", "COMB", "Makes the sound ring like a tuned string.",
     big("One frequency and its whole multiples, each softer than the last", teeth + text(40, 178, "FREQ", 13), 500, 184, "Tune FREQ to a note of your song, and everything that passes makes it sing.")
     + controls(c("FREQ", "combFreq", "The frequency it rings at."), c("RING", "combRing", "How long it goes on ringing."), c("AMOUNT", "combAmount", "How much of the ringing you hear."))
     + f'<div class="note"><h3>Which number for which note</h3><table class="tones"><tbody>{tones}</tbody></table></div>', False)
sunk = line("M0 24H500", 1.2, S) + line("M2 14V160M250 14V160M498 14V160", 1.2, S) + curve(lambda t: 24 + 58 * (1 - cos(4 * pi * t)), 2, 498, 2.4) + arrow(125, 30, 125, 132, 1.4) + text(135, 88, "DEPTH", 13, "start") + arrow(250, 170, 494, 170, 1.4) + arrow(494, 170, 254, 170, 1.4) + text(372, 162, "CYCLE", 13)
page(31, "FX", "SINK", "The pitch sinks slowly, then climbs back, always in time with the song.",
     big("The pitch goes down and up again, twice", sunk, 500, 178, "It is the one effect that follows the tempo with SYNC on or off.")
     + controls(c("CYCLE", "sinkCycle", "How long one fall and one rise take."), c("DEPTH", "sinkDepth", "How far it sinks."), c("TAIL", "sinkTail", "How long a sound keeps sinking after it was played.")), False)
places["FX"] += [("RECAST", 28), ("SIFT, SMEAR and AURORA", 29), ("COMB and SINK", 30)]

# --- Presets
# Names for the drawing only: the presets change too often to be listed here.
found = {"Space": ("Slow Dawn", "Far Shore"), "Motion": ("Drifting", "Current"), "Rhythm": ("Steps", "Relay"), "Traces": ("Grey Sea", "Dust"), "Extremes": ("Torn", "Landslide")}
tag = lambda x, w, t: f'<rect x="{x}" y="56" width="{w}" height="20" rx="10" fill="none" stroke="{S}" stroke-width="1.2"/>' + text(x + w / 2, 70, t, 10)
browser = box(1, 48, 999, 359) + line("M352 17l-6 6 6 6M648 17l6 6-6 6", 1.8) + text(500, 30, "Slow Dawn", 20) + line("M330 62V345", 1.2, S) + text(24, 96, "Init", 18, "start") \
    + text(24, 166, "FACTORY", 18, "start", 700) + text(24, 216, "USER", 18, "start") + text(24, 266, "ARTIST", 18, "start") + f'<g transform="translate(66 6) scale(1.36 1.28)">{"".join(tag(*t) for t in ((208, 66, "DRUMS"), (282, 70, "GUITAR"), (360, 56, "KEYS"), (424, 72, "VOCALS"), (504, 54, "PADS")))}</g>' \
    + "".join(text(352 + 126 * i, 160, g.upper(), 15, "start") + "".join(text(352 + 126 * i, 194 + 30 * k, p, 16, "start", 400) for k, p in enumerate(ps)) for i, (g, ps) in enumerate(found.items())) \
    + line("M350 270H980", 1.2, S) + text(352, 316, "Turns a few notes into a slow swell", 17, "start", 400)
page(32, "Presets", "Choosing a preset", "Click the name at the top of the window to open the list. The arrows beside it go from one to the next.",
     plate(f'<svg viewBox="0 0 1000 360" role="img" aria-label="The list of presets, drawn in outline, with numbered parts">{browser}</svg>', [(1, 692, 64, None), (2, 86, 250, None), (3, 146, 445, None), (4, 114, 583, None), (5, 126, 722, None), (6, 868, 250, None), (7, 666, 861, None)])
     + key((1, "Name and arrows", "A dot means that something has moved since you loaded it.", 0), (2, "Init", "Every setting where it starts. The way back from anything.", 0),
           (3, "FACTORY", "The ones that come with Nebula FX.", 0), (4, "USER", "Yours, and those you receive.", 33), (5, "ARTIST", "Presets by invited artists, each with a list of their own.", 0), (6, "Tags", "Keep only what suits a source. The arrows then stay among those. A second click shows everything.", 0), (7, "The line below", "What the preset under your mouse does.", 0))
     + f'<div class="withicon">{figure("The RANDOM die", button(4, 4, "random", 44), "", 52, 52)}<div><h3>RANDOM</h3><p>In MAIN, a click throws the die: a new sound, within musical limits. Your levels, MIX, PITCH and SYNC stay as they are. The left arrow beside the name takes back each throw.</p><p>To keep what you like, click the name of a control. It turns violet, and RANDOM leaves it alone. The title of a panel locks the whole panel. A right-click on the die unlocks everything.</p></div></div>')
form = box(1, 1, 999, 229) + text(24, 34, "SAVE PRESET", 14, "start") + text(24, 62, "NAME", 11, "start") + box(24, 70, 480, 100, 4, 1.4) + text(36, 90, "Grey Morning", 15, "start", 400) + text(520, 62, "MADE BY", 11, "start") + box(520, 70, 976, 100, 4, 1.4, S) + text(532, 90, "You", 15, "start", 400) \
    + text(24, 130, "WORKS BEST ON", 11, "start") + f'<g transform="translate(-60 60)">{"".join(tag(*t) for t in ((208, 66, "DRUMS"), (282, 70, "GUITAR"), (360, 56, "KEYS"), (424, 72, "VOCALS"), (504, 54, "PADS"), (566, 86, "TEXTURES")))}</g>' + text(24, 164, "DESCRIPTION, OPTIONAL", 11, "start") + box(24, 172, 700, 202, 4, 1.4, S) + text(36, 192, "One short line", 14, "start", 400) + box(780, 180, 870, 210, 4, 1.4, S) + text(825, 200, "CANCEL", 12) + box(886, 180, 976, 210, 4, 1.8) + text(931, 200, "SAVE", 12)
page(33, "Presets", "Saving and sharing yours", "SAVE, in MAIN, keeps the sound you hear under a name.",
     big("The form that saves a preset", form, 1000, 230)
     + steps(("Give it a name and say who made it", "If the preset exists already, the button says REPLACE.", ""), ("Add tags and one short line, if you like", "They help others find it.", ""), ("Press SAVE", "Your preset is now in the list, under USER.", ""))
     + "<h3 class='part'>Sharing</h3><p>Each preset is one file, in <kbd>Documents\\ORBITAL SYSTEM\\Nebula\\Presets</kbd>. SHOW IN FOLDER, in the list, takes you there. Send the file to share it. To use one you received, put it anywhere in that folder and open the list again: it is under USER.</p>"
     + note("What a preset holds", "All of MAIN, ADV and FX. It leaves alone whether FREEZE is pressed, BYPASS, CLEAN LOW, the window’s size and how the nebula is drawn."))

# --- Reference
about = box(1, 1, 620, 300) + text(24, 34, "VERSION", 11, "start") + f'<text x="24" y="64" font-size="26" font-family="Gilda Display" fill="{I}">0.1.0</text>' + "".join(box(24, 86 + 40 * i, 270, 116 + 40 * i, 4, 1.8 if i == 0 else 1.2, I if i == 0 else S) + text(147, 105 + 40 * i, t, 12) for i, t in enumerate(("OPEN THE MANUAL", "REPORT A PROBLEM", "SHARE AN IDEA"))) \
    + line("M300 24V200", 1.2, S) + text(324, 34, "YOUR SETUP", 11, "start") + "".join(text(324, 66 + 26 * i, t, 13, "start", 400) + line(f"M410 {62 + 26 * i}H{560 - 30 * (i % 3)}", 6, S) for i, t in enumerate(("DAW", "System", "Graphics", "Audio"))) + box(324, 166, 570, 196, 4, 1.2, S) + text(447, 185, "COPY THESE DETAILS", 12) \
    + line("M24 220H596M24 238H440M24 254H380", 1.2, S) + box(24, 270, 38, 284, 2, 1.4) + line("M27 277l3 4 6-8", 1.6) + text(48, 282, "LOOK FOR NEW VERSIONS", 12, "start")
page(34, "Reference", "Behind the logo", "The logo and the name open a small panel. A short click is all it takes.",
     big("The panel behind the logo", about, 622, 302)
     + controls(("Open the manual", "", "You are here. A copy for when you are offline comes with Nebula FX: “Nebula manual” in the Start menu."), ("Report a problem, share an idea", "", "Opens a form in your browser, with the version and your setup filled in. No account needed. Nothing leaves before you send it."),
                ("Copy these details", "", "Copies what the panel shows, for a message to someone who helps you."),
                ("Look for new versions", "", "At most once a day, Nebula FX asks GitHub whether a newer version is out. If so, a star twinkles beside its name, and a line here opens the download page. It installs nothing. The request says nothing about you, but GitHub sees your IP address. Clear the box and Nebula FX never goes online.")))
page(35, "Reference", "If something is off", "", '<dl class="help">' + "".join(f"<div><dt>{q}</dt><dd>{a}</dd></div>\n" for q, a in (
     ("No sound", "Look at BYPASS, IN and OUT first. If FREEZE is on, it may have frozen a silence: release it. With SIFT on, a high AMOUNT lets very little through. Init brings a sound back for sure."),
     ("It got loud, or it won’t stop", "PANIC, at the bottom left. Then lower MEMORY."),
     ("The sound comes late", "POSITION is a delay: bring it to 0. PITCH away from 0 adds 270 ms when you play live, and TIDE up to 96 ms when POSITION is lower than that."),
     ("A knob does nothing", "LENGTH only works with LOOP BAR, PLAY only in SYNC, RETURN only with STRETCH above 0. An effect’s knobs wait for its switch."),
     ("The nebula’s place is empty", "It needs a graphics card with OpenGL 3.2. Check that the settings menu is not on Off, and update your graphics driver. The sound works without it."),
     ("The computer struggles", "If it is the picture, choose Light in the settings menu. If it is the sound, lower DENSITY, or use larger audio buffers in your DAW."),
     ("Will projects sound the same in the next version?", "That is the aim, but this is still an alpha. Render the tracks you want to keep as they are."),
     ("Something else", '<a class="link" href="https://aester-orbitalsystem.github.io/nebula-feedback/#problem">Report it</a>. No account needed, in English or French.'))) + "</dl>")
page(36, "Reference", "The keyboard in FL Studio", "A click in a plugin gives it the keyboard, and Space no longer starts the song. One option hands FL Studio the keys that Nebula FX does not use.",
     '<ol class="shots">' + "".join(f'<li><p><span class="n">{i}</span>{t}</p><img src="img/fl-studio-{i}.png" width="{w}" height="{h}" alt="{a}" loading="lazy"></li>' for i, t, w, h, a in (
         (1, "Click FL Studio’s own gear, at the top left of the window’s frame. It is not the settings icon of Nebula, which is at the top right.", 422, 80, "FL Studio's gear, at the left of the name Nebula in the window's frame"),
         (2, "Click the plug with a gear, in the bar that appears.", 422, 69, "The icon of a plug with a gear, the second one in the bar"),
         (3, "Open Troubleshooting, then switch on “Allow FL Studio to process keyboard presses when the keyboard focus option is on”.", 555, 295, "The Troubleshooting tab, with the option at the bottom of the list"))) + "</ol>")

# Each row: the name on screen, the setting, and the one that takes over in SYNC.
groups = {
    37: [("MAIN", [("SIZE", "size", "sizeNote"), ("DENSITY", "density", "densityNote"), ("POSITION", "position", "positionNote"), ("PITCH", "pitch"), ("TEXTURE", "texture"), ("FREEZE", "freeze"), ("MIX", "mix"), ("SYNC", "sync"), ("BYPASS", "bypass")]),
         ("Grain engine", [("SHAPE", "shape"), ("SPREAD", "spread"), ("JITTER", "jitter"), ("REVERSE", "reverse")]),
         ("Algorithm", [("ALGORITHM", "algorithm")])],
    38: [("Position", [("FREEZE", "freezeMode"), ("START", "freezeStart"), ("LENGTH", "freezeLength"), ("RANGE", "range", "rangeNote"), ("ROAM", "roam"), ("STRETCH", "stretch"), ("RETURN", "stretchTime", "stretchTimeNote"), ("MEMORY", "memory")]),
         ("Spatial and levels", [("WIDTH", "width"), ("PAN", "pan"), ("MONO LOW", "monoLow"), ("CLEAN LOW", "cleanLowOn"), ("Its frequency", "cleanLow"), ("IN", "inLevel"), ("OUT", "outLevel")]),
         ("DRIFT", [("REACH", "driftReach", "driftReachNote"), ("RATE", "driftRate", "driftRateNote"), ("WANDER", "driftWander"), ("REVERSE", "driftReverse")])],
    39: [("ORBIT", [("RADIUS", "orbitRadius"), ("RATE", "orbitRate", "orbitRateNote"), ("GAP", "orbitGap", "orbitGapNote"), ("RESONANCE", "orbitResonance"), ("PLAY", "orbitPlay")]),
         ("HALO", [("GLOW", "haloGlow"), ("DIFFUSE", "haloDiffuse"), ("BLOOM", "haloBloom", "haloBloomNote"), ("TINT", "haloTint")]),
         ("TIDE", [("FLOW", "tideFlow", "tideFlowNote"), ("RATE", "tideRate", "tideRateNote"), ("SWELL", "tideSwell"), ("WAVES", "tideWaves")]),
         ("AFTERIMAGE", [("EXPOSE", "afterExpose"), ("RATE", "afterRate", "afterRateNote"), ("LINGER", "afterLinger", "afterLingerNote"), ("BLUR", "afterBlur")])],
    40: [("LFO 1 and LFO 2", [("Shape, first five", "lfo1Shape"), ("Shape, the others", "lfo1Bank"), ("RATE", "lfo1Rate", "lfo1RateNote"), ("DEPTH", "lfo1Depth"), ("LEAN", "lfo1Lean"), ("FLARE", "lfo1Wild"), ("SMOOTH", "lfo1Smooth"), ("START", "lfo1Phase"), ("Target", "lfo1Target")]),
         ("RECAST", [("RECAST", "recastOn"), ("MATTER", "recastMatter"), ("AMOUNT", "recastAmount"), ("NOTES", "recastNotes"), ("BRIGHT", "recastBright"), ("SCALE", "recastScale"), ("KEY", "recastKey"), ("RETUNE", "recastRetune")])],
    41: [("SIFT", [("SIFT", "siftOn"), ("FFT", "siftSize"), ("AMOUNT", "siftAmount"), ("TILT", "siftTilt")]),
         ("SMEAR", [("SMEAR", "smearOn"), ("AMOUNT", "smearAmount"), ("LENGTH", "smearLength", "smearLengthNote")]),
         ("AURORA", [("AURORA", "auroraOn"), ("WIDTH", "auroraWidth"), ("RATE", "auroraRate")]),
         ("COMB", [("COMB", "combOn"), ("FREQ", "combFreq"), ("RING", "combRing", "combRingNote"), ("AMOUNT", "combAmount")]),
         ("SINK", [("SINK", "sinkOn"), ("CYCLE", "sinkCycle"), ("DEPTH", "sinkDepth"), ("TAIL", "sinkTail", "sinkTailNote")])]}
starts = {"lfo1Depth": "+100 %", "lfo1Bank": "none"}   # what a new Nebula sets, instead of the parameter's own default
seen = set()
def cell(i, label):
    ids = [i] + ([i.replace("1", "2", 1)] if i.startswith("lfo") else [])
    seen.update(ids)
    s = settings[i]
    return f'<td data-label="{label}" data-p="{i}"><span>{"7 choices" if i == "recastScale" else reach(i)}</span><small>{starts.get(i, shown(s, s["start"]).lower() if s["choices"] == ["Off", "On"] else shown(s, s["start"]))}</small>' + "".join(f'<i data-p="{t}"></i>' for t in ids[1:]) + "</td>"
for n, tables in groups.items():
    body = "".join(f'<tbody><tr class="group"><th colspan="4" scope="rowgroup">{name}</th></tr>' + "".join(f'<tr><th scope="row">{r[0]}</th>{cell(r[1], "Range")}' + (cell(r[2], "In SYNC") if len(r) > 2 else '<td class="none"></td>') + f'<td data-label="LFO" class="lfo">{"●" if settings[r[1]]["lfo"] else ""}</td></tr>\n' for r in rs) + "</tbody>" for name, rs in tables)
    page(n, "Reference", "Every setting" if n == 37 else "Every setting, continued", "What your DAW sees, for automation. A dot in the last column means that an LFO can move it." if n == 37 else "",
         f'<table class="all"><thead><tr><th scope="col">Name</th><th scope="col"><span>Range</span><small>Starts at</small></th><th scope="col"><span>In SYNC</span><small>Starts at</small></th><th scope="col">LFO</th></tr></thead>{body}</table>' + ("<p class='quiet'>Target only serves projects from alpha 1, where an LFO moved a single control.</p>" if n == 40 else ""), n == 37)
if missing := settings.keys() - seen: sys.exit(f"Give these settings a place in tools/manual/book.py: {', '.join(sorted(missing))}")

index = {"AFTERIMAGE": 23, "Algorithms": 18, "AURORA": 29, "LFO bank": 26, "BLOOM": 21, "BLUR": 23, "BRIGHT": 28, "BYPASS": 10, "CHAOS": 26, "CLEAN LOW": 17, "COMB": 30, "CYCLE": 31, "DENSITY": 9, "DEPTH, LFO": 25, "DEPTH, SINK": 31, "DIFFUSE": 21, "DRIFT": 19,
         "EXPOSE": 23, "FFT": 29, "FL Studio": 36, "FLARE": 25, "FLOAT": 26, "FLOW": 22, "FREEZE": 12, "FREQ": 30, "GAP": 20, "Settings": 11, "GLOW": 21, "Grain": 6, "HALO": 21, "HOLD": 12, "IN": 17, "Init": 32, "Installing": 4, "JITTER": 15, "Keyboard": 7, "LEAN": 25, "LEAPS": 26,
         "KEY": 28, "LENGTH, FREEZE": 12, "LENGTH, SMEAR": 29, "LFO": 24, "LINGER": 23, "Links": 24, "LOOP BAR": 12, "MATTER": 28, "MEMORY": 16, "MIX": 10, "MONO LOW": 17, "NOTES": 28, "ORBIT": 20, "OUT": 17, "PAN": 17, "PANIC": 10, "PITCH": 9, "PLAY": 20, "POSITION": 9, "Presets": 32,
         "RADIUS": 20, "RANDOM": 32, "RANGE": 16, "RATE, LFO": 25, "REACH": 19, "RECAST": 28, "RESONANCE": 20, "RETURN": 16, "RETUNE": 28, "REVERSE": 15, "RING": 30, "ROAM": 16, "SCALE": 28, "Sharing": 33, "SHAPE": 15, "SIFT": 29, "SINK": 31, "SIZE": 9, "SMEAR": 29, "SMOOTH": 25, "SPREAD": 15,
         "START, FREEZE": 12, "START, LFO": 25, "STRETCH": 16, "SWELL": 22, "SYNC": 13, "TAIL": 31, "Tags": 32, "TEXTURE": 9, "TIDE": 22, "TILT": 29, "TINT": 21, "Typing a value": 7, "Updates": 34, "WANDER": 19, "WAVES": 22, "WIDTH, AURORA": 29, "WIDTH, SPATIAL": 17, "Window size": 11,
         "Patience": 11, "Sleep": 11, "Weight": 9, "Comet": 11, "Crab": 11, "Pearls": 11, "Solstice": 11, "Wishes": 11}
french_words = table(Path(__file__).with_name("fr.txt"))
def index_of(words):
    """Each word goes under its own letter, in the language it is shown in, and is left as it is in the table."""
    letters, plain = {}, lambda w: unicodedata.normalize("NFD", words.get(w, w)).encode("ascii", "ignore").decode()
    for w in sorted(index, key=lambda w: plain(w).lower()): letters.setdefault(plain(w)[0].upper(), []).append(f'<a href="#p{index[w]}">{w}<b>{index[w]}</b></a>')
    return '<div class="index">' + "".join(f"<section><h3>{l}</h3>{''.join(ws)}</section>" for l, ws in letters.items()) + "</div>"
page(42, "Reference", "Index", "", index_of({}))

switcher = '<p class="choices" hidden><button type="button" class="language">Français</button><button type="button" class="light" data-dark="Dark pages" data-light="Light pages"><svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="8.5" fill="none" stroke="currentColor" stroke-width="1.6"/><path d="M12 3.5a8.5 8.5 0 0 1 0 17z" fill="currentColor"/></svg><span></span></button></p>'
first = f'''<section class="page cover left" id="cover">
{switcher}
<h1>Nebula FX</h1>
<p class="what">Manual</p>
{cover()}
<p class="maker"><b>AESTER</b> from <b>ORBITAL SYSTEM</b><br>Version {version}</p>
</section>
<section class="page right" id="contents">
<h2>Contents</h2>
<ol class="contents">{"".join(f'<li><h3>{s}</h3><div>' + "".join(f'<a href="#p{n}">{t}<b>{n}</b></a>' for t, n in sorted(places[s], key=lambda e: e[1])) + "</div></li>" for s in sections)}</ol>
<p class="foot"><b>3</b></p>
</section>
'''
last = '''<section class="page right end">
<svg viewBox="0 0 500 40" aria-hidden="true">''' + line("M0 30H436l4-9 5 15 4-6h9l3-5 4 8 3-3H500", 1.1, S, ' stroke-linejoin="round"') + '''</svg>
<p>Nebula FX is made by AESTER from ORBITAL SYSTEM. It is free software under the GNU AGPLv3, without any warranty.</p>
<p>Its code, its new versions and its licences are <a class="link" href="https://github.com/aester-orbitalsystem/nebula-granular-fx">on GitHub</a>.</p>
<p class="quiet">Set in Archivo and Gilda Display, under the SIL Open Font License. VST is a registered trademark of Steinberg Media Technologies GmbH.</p>
</section>
'''
english = first + "".join(pages[n] for n in sorted(pages)) + last
in_french, missing, unused = translate(english.replace(index_of({}), index_of(french_words)), french_words, french)
if missing: sys.exit("Translate these in tools/manual/fr.txt:\n" + "\n".join(missing))
if unused: print("No longer in the manual, take out of fr.txt:", *unused, sep="\n")
in_french = re.sub(r'(id="|href="#)(p\d|cover|contents)', r"\1fr-\2", in_french).replace(">Français</button>", ">English</button>").replace("Dark pages", "Pages sombres").replace("Light pages", "Pages claires")
in_french = re.sub(r'(<th scope="row">)([A-G])(?=</th>)', lambda m: m[1] + dict(A="La", C="Do", D="Ré", E="Mi", F="Fa", G="Sol")[m[2]], in_french)
(root / "docs/manual/index.html").write_text(f'''<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>Nebula FX manual</title>
<meta name="description" content="Every control of Nebula FX, explained page by page with drawings.">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'self' file:; img-src 'self' file: data:; font-src 'self' file:; style-src 'self' file: 'unsafe-inline'; base-uri 'none'; form-action 'none'">
<meta name="referrer" content="no-referrer">
<meta name="viewport" content="width=device-width">
<link rel="stylesheet" href="manual.css">
<script src="manual.js"></script>
</head>
<body>
<!-- Written by tools/manual/book.py. Change the text there. -->
<main class="book" lang="en">
{english}</main>
<main class="book" lang="fr">
{in_french}</main>
</body>
</html>
''')
print(f"{len(pages) + 3} pages, {len(seen)} settings")
