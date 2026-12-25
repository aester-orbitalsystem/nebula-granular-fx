"""The drawings of the manual: lines, and one shade of grey for the grains. Everything is SVG, in the shades of the page."""
import math, re

I, S, P, Y = "var(--ink)", "var(--soft)", "var(--paper)", "var(--grain)"
W, H, B = 200, 84, 46   # a small figure, and the line its recording lies on
pi, sin, cos = math.pi, math.sin, math.cos


def line(d, width=1.5, colour=I, extra=""): return f'<path d="{d}" fill="none" stroke="{colour}" stroke-width="{width}"{extra}/>'
def dot(x, y, r, colour=I, extra=""): return f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{r}" fill="{colour}"{extra}/>'
def text(x, y, t, size=12, anchor="middle", weight=500, colour=I):
    return f'<text x="{x}" y="{y}" font-size="{size}" text-anchor="{anchor}" font-weight="{weight}" fill="{colour}">{t}</text>'
def lighter(points, near=.06):
    """The same line without the points that change nothing to the eye."""
    kept, todo = {0, len(points) - 1}, [(0, len(points) - 1)]
    while todo:
        a, b = todo.pop()
        (ax, ay), (bx, by) = points[a], points[b]
        long = math.hypot(bx - ax, by - ay) or 1
        off = [abs((bx - ax) * (ay - y) - (ax - x) * (by - ay)) / long for x, y in points[a + 1:b]]
        if off and max(off) > near: m = a + 1 + off.index(max(off)); kept.add(m); todo += [(a, m), (m, b)]
    return [points[i] for i in sorted(kept)]
def through(points, width=1.8, colour=I, extra=""):
    return line("M" + " ".join(f"{x:.1f} {y:.1f}" for x, y in lighter(points)), width, colour, extra + ' stroke-linejoin="round"')
def curve(f, x0=0, x1=W, width=1.8, colour=I, steps=200, extra=""):
    return through([(x0 + (x1 - x0) * i / steps, f(i / steps)) for i in range(steps + 1)], width, colour, extra)
def values(v, x0=2, x1=198, y=42, tall=28, width=1.8, colour=I):
    return through([(x0 + (x1 - x0) * i / (len(v) - 1), y - tall * a) for i, a in enumerate(v)], width, colour)
def arrow(x0, y0, x1, y1, width=1.5, colour=I, size=6):
    a = math.atan2(y1 - y0, x1 - x0)
    ends = "".join(f"M{x1 - size * cos(a + t):.1f} {y1 - size * sin(a + t):.1f}L{x1} {y1}" for t in (.7, -.7))
    return line(f"M{x0} {y0}L{x1} {y1}{ends}", width, colour)


# The recording, and the grains cut from it.
def wave(x):
    strength = .25 + .75 * abs(sin(x * .045 + .4)) ** 1.5 * (.6 + .4 * sin(x * .013 + 1))
    return max(.08, strength * abs(sin(x * .71) * .55 + sin(x * .29 + 1) * .45))
def recording(x0=2, x1=W, y=B, tall=26, colour=S, step=3, width=1.2):
    return line("".join(f"M{x} {y - wave(x) * tall:.1f}V{y + wave(x) * tall:.1f}" for x in range(x0, x1, step)), width, colour)
def grain(x, w, h=1, floor=B + 30, tall=64, lean=0, fill=.75):
    top, a = floor - tall * h, w / 2
    # Each side is a half cosine, as in the plugin, so that a leaning grain never turns back in time.
    peak = x + lean * a
    side = lambda x0, y0, x1, y1: f"C{x0 + (x1 - x0) * .3642:.1f} {y0:.1f} {x1 - (x1 - x0) * .3642:.1f} {y1:.1f} {x1:.1f} {y1:.1f}"
    d = f"M{x - a:.1f} {floor}" + side(x - a, floor, peak, top) + side(peak, top, x + a, floor)
    return f'<path d="{d}Z" fill="{Y}" fill-opacity="{fill}"/>' + line(d, 1.2)
def floor(y=B + 30, x0=0, x1=W): return line(f"M{x0} {y}H{x1}", 1.5)
def now(x=192, y0=6, y1=B + 30): return line(f"M{x} {y0}V{y1}", 2)
def grains(*places, w=34, **how): return "".join(grain(x, w, **how) for x in places)

def figure(label, body, caption="", w=W, h=H):
    said = f"<figcaption>{caption}</figcaption>" if caption else ""
    return f'<figure><svg viewBox="0 0 {w} {h}" role="img" aria-label="{label}">{body}</svg>{said}</figure>'

# A ring of the plugin: 270 degrees, from the lower left.
def dial(x, y, part, r=36, width=5, middle=False, mark=""):
    at = lambda t, q=r: f"{x + q * sin((t - .5) * 1.5 * pi):.1f} {y - q * cos((t - .5) * 1.5 * pi):.1f}"
    a, b = sorted((.5, part)) if middle else (0, part)
    arc = line(f"M{at(a)}A{r} {r} 0 {int((b - a) * 1.5 > 1)} 1 {at(b)}", width) if b > a else ""
    return line(f"M{at(0)}A{r} {r} 0 1 1 {at(1)}", width, S) + arc + (text(x, y + r * .13, mark, r * .38) if mark else "")
def slider(x0, x1, y, part, width=6): return line(f"M{x0} {y}H{x1}", width, S) + line(f"M{x0} {y}H{x0 + (x1 - x0) * part}", width)
def button(x, y, kind, size=33):
    r = f'<rect x="{x}" y="{y}" width="{size}" height="{size}" rx="5" fill="none" stroke="{I}" stroke-width="1.6"/>'
    cx, cy, u = x + size / 2, y + size / 2, size / 33
    if kind == "panic": return r + line(f"M{cx} {cy - 9 * u}v{10 * u}M{cx} {cy + 7 * u}v.5", 1.8 * u, I, ' stroke-linecap="round"')
    if kind == "freeze": return r + line("".join(f"M{cx - 9 * u * cos(t):.1f} {cy - 9 * u * sin(t):.1f}L{cx + 9 * u * cos(t):.1f} {cy + 9 * u * sin(t):.1f}" for t in (pi / 2, pi / 6, -pi / 6)), 1.5 * u)
    if kind == "random": return r + "".join(dot(cx + 6.7 * u * a, cy + 6.7 * u * b, 2.2 * u) for a, b in ((-1, -1), (1, -1), (0, 0), (-1, 1), (1, 1)))
    return r + line(f"M{cx} {cy - 9 * u}v{8 * u}M{cx - 5.5 * u} {cy - 5 * u}a{8 * u} {8 * u} 0 1 0 {11 * u} 0", 1.6 * u)
def box(x, y, x1, y1, r=7, width=1.4, colour=I): return f'<rect x="{x}" y="{y}" width="{x1 - x}" height="{y1 - y}" rx="{r}" fill="none" stroke="{colour}" stroke-width="{width}"/>'
def menu(x, y, w, t, size=11): return box(x, y, x + w, y + 22, 4, 1.1, S) + text(x + 9, y + 15, t, size, "start") + line(f"M{x + w - 17} {y + 9}l4 4 4-4", 1.2)
def switch(x, y, on):
    return (f'<rect x="{x}" y="{y}" width="26" height="14" rx="7" fill="{I if on else "none"}" stroke="{I}" stroke-width="1.2"/>' + dot(x + (19 if on else 7), y + 7, 4, P if on else I))

LOGO = "M27 46C12 53 0 51 5 41 12 27 47 9 72 8 89 8 88 17 70 28"
STAR = "M0-13C.6-4.5 1.6-2.4 11-1 1.6 0 .4 2.4-1.5 15-2.1 2.6-3.4.6-13 .6-3.8-1.2-2-3.6 0-13Z"

# The plugin's window, 1000 x 500. Its places are those of plugin/ui/Grid.h, which counts 1440 x 720.
px = lambda v: round(v / 1.44, 1)
def window(tab, inside, label):
    w = box(1, 1, 999, 499)
    w += line("M137 18V48M733 22V43M935 22V43", 1.4, S)
    w += f'<g transform="translate(18 18) scale(.42)">{line(LOGO, 3.6)}<path transform="translate(46 28) scale(1.15)" d="{STAR}" fill="{I}"/></g>'
    w += text(64, 30, "ORBITAL", 12, "start") + text(64, 44, "SYSTEM", 12, "start")
    w += f'<text x="158" y="41" font-size="26" font-family="Gilda Display" fill="{I}">Nebula</text>' + line("M250 32l5 5 5-5", 1.6)
    if tab == "MAIN": w += line("M324 27l-5 5 5 5M564 27l5 5-5 5", 1.6) + text(444, 37, "Init", 15) + text(610, 37, "SAVE", 13)
    w += text(689, 37, "SYNC", 13)
    for x, t in ((778, "MAIN"), (844, "ADV"), (901, "FX")):
        w += text(x, 37, t, 13) + (line(f"M{x - 25} 46H{x + 25}", 1.6) if t == tab else "")
    w += f'<g transform="translate(6 6)"><circle cx="958" cy="26" r="6" fill="none" stroke="{I}" stroke-width="1.6"/>' + line("M958 16v3M958 33v3M948 26h3M965 26h3M951 19l2 2M963 31l2 2M965 19l-2 2M953 31l-2 2", 1.6) + "</g>"
    w += button(px(28), 433, "panic") + text(px(52), 481, "PANIC") + button(px(1364), 433, "bypass") + text(px(1388), 481, "BYPASS")
    if tab != "MAIN":
        for x, t in ((px(52), "IN"), (px(1388), "OUT")): w += line(f"M{x} 67V397", 6, S) + line(f"M{x} 170V397", 6) + text(x, 420, t)
    return f'<svg viewBox="0 0 1000 500" role="img" aria-label="{label}">{w}{inside}</svg>'

OUTER, INNER = "M150 92C230 58 300 98 400 88S560 118 620 104 740 128 700 172 640 246 560 238 440 262 370 232 250 220 210 172 96 124 150 92Z", "M250 118C320 92 380 128 450 122S580 144 590 170 520 212 460 202 350 208 310 172 208 142 250 118Z"
def cloud(dx=0, dy=0, size=1):
    stroke = 1.6 if size > .5 else 1.3 / size
    return f'<g transform="translate({dx} {dy}) scale({size})">' + line(OUTER, stroke, S) + line(INNER, stroke, S) + "</g>"

def main_view():
    x = lambda i: px(240 * (i + 1))
    w = cloud() + "".join(dial(x(i), 336, v) + text(x(i), 399, t, 13) for i, (v, t) in enumerate(((.47, "SIZE"), (.5, "DENSITY"), (.37, "POSITION"), (.5, "PITCH"), (.28, "TEXTURE"))))
    w += button(px(122), 433, "freeze") + text(px(146), 481, "FREEZE") + button(px(216), 433, "random") + text(px(240), 481, "RANDOM") + slider(215, 843, 450, .5) + text(904, 455, "MIX", 13)
    return window("MAIN", w, "The MAIN view, drawn in outline, with seventeen numbered parts")

# The rings of a panel. x is the first one's middle, apart the distance to the next, both on 1440.
def small_dials(x, apart, y, *named, r=27):
    return "".join(dial(px(x + apart * i), y, v, r, 4) + text(px(x + apart * i), y + r + 16, t, 10.5) for i, (t, v) in enumerate(named))
UPPER, LOWER = 182, 421   # where they stand
def panel(x0, x1, y0, y1, title): return box(px(x0), px(y0), px(x1), px(y1)) + text(px(x0) + 52, px(y0) + 26, title, 12, "start")

def adv_view():
    w = "".join(panel(*p) for p in ((92, 712, 92, 348, "GRAIN ENGINE"), (728, 1348, 92, 348, "POSITION"), (92, 500, 364, 692, "ALGORITHM"), (516, 924, 364, 692, "MODULATION"), (940, 1348, 364, 692, "SPATIAL")))
    w += grain(349, 90, 1, 138, 52)
    w += small_dials(152, 100, UPPER, ("SHAPE", .5), ("SIZE", .47), ("DENSITY", .5), ("SPREAD", 0), ("JITTER", 0), ("REVERSE", 0))
    w += menu(px(748), 121, 97, "HOLD") + menu(px(900), 121, 75, "FREE") + menu(px(1020), 121, 75, "1 BAR") + recording(803, 921, 111, 22) + line("M875 88V134", 2)
    w += small_dials(788, 100, UPPER, ("POSITION", .37), ("RANGE", 0), ("ROAM", 0), ("STRETCH", 0), ("RETURN", .6), ("MEMORY", 0))
    w += menu(px(304), 268, 122, "ORBIT") + orbit(143, 340, .42) + small_dials(152, 144, LOWER, ("RADIUS", .6), ("RATE", .35), ("GAP", .45))
    w += box(px(728), 268, px(904), 291, 4, 1.1, S) + line(f"M{px(816)} 268V291", 1.1, S) + text(px(772), 283, "LFO 1", 11) + text(px(860), 283, "LFO 2", 11)
    w += curve(lambda t: 340 - 28 * sin(4 * pi * t), px(516) + 2, px(924) - 2, 1.6) + small_dials(576, 96, LOWER, ("RATE", .4), ("DEPTH", 1))
    w += "".join(text(px(728), y + 4, t, 10.5, "start") + slider(565, 625, y, v, 4) for y, t, v in ((397, "LEAN", 0), (421, "SMOOTH", 0), (445, "START", 0)))
    w += text(px(1328), 283, "CLEAN LOW", 11, "end") + fan(px(1144), 378, 58) + small_dials(1000, 144, LOWER, ("WIDTH", .5), ("PAN", 0), ("MONO LOW", .25))
    return window("ADV", w, "The ADV view, drawn in outline, with numbered panels")

def fx_view():
    w = cloud(60, -2, .88) + panel(92, 500, 364, 692, "RECAST") + panel(516, 1136, 364, 692, "SPECTRAL")
    w += box(px(1152), 78, px(1328), 101, 4, 1.1, S) + line(f"M{px(1240)} 78V101", 1.1, S) + text(px(1196), 94, "LFO 1", 11) + text(px(1284), 94, "LFO 2", 11)
    w += switch(px(480) - 26, 272, True) + menu(px(112), 299, px(136), "SAW") + menu(px(260), 299, px(136), "MINOR") + menu(px(408), 299, px(72), "A")
    w += "".join(through([(px(112) + 42.5 * i + d, y + e) for i in range(6) for d, e in ((0, 0), (32, -9), (34, 0))], 1.3) for y in (349, 363, 377))
    w += small_dials(152, 96, LOWER, ("AMOUNT", 1), ("NOTES", .6), ("BRIGHT", .55), ("RETUNE", .4))
    w += threads(480, 770, 316) + menu(px(536), 310, px(106), "1024")
    for x, t, a, b in ((536, "SIFT", ("AMOUNT", .7), ("TILT", .6)), (740, "SMEAR", ("AMOUNT", .55), ("LENGTH", .6)), (944, "AURORA", ("WIDTH", .65), ("RATE", .35))):
        w += text(px(x), 380, t, 11, "start") + switch(px(x + 172) - 26, 369, True) + small_dials(x + 40, 92, LOWER, a, b)
    for a, t in ((1152, "COMB"), (1258, "SINK")): w += box(px(a), px(364), px(a + 90), px(692)) + text(px(a + 45), 311, t, 12) + switch(px(a + 45) - 13, 321, False)
    w += line("M822 352V456" + "".join(f"M822 {y}h{12 + (y % 3)}" for y in range(356, 456, 9)), 1.3) + curve(lambda t: 352 + 104 * t, 897, 897, 1.3, S) + through([(897 + 18 * sin(pi * t / 40), 352 + 104 * t / 40) for t in range(41)], 1.6)
    return window("FX", w, "The FX view, drawn in outline, with numbered panels")

# What the algorithms do.
def orbit(x, y, size=1, comets=True):
    w = dot(x, y, 5 * size + 1.5)
    for r, a in ((46, 2.6), (84, .5), (122, 3.9)):
        w += f'<ellipse cx="{x}" cy="{y}" rx="{r * size:.1f}" ry="{r * size * .42:.1f}" fill="none" stroke="{S}" stroke-width="1.4"/>'
        w += dot(x + r * size * cos(a), y + r * size * .42 * sin(a), 9 * size + 1.5, Y, f' stroke="{I}" stroke-width="1.2"')
    return w
def fan(x, y, r):
    return line("".join(f"M{x} {y}L{x + r * 1.15 * sin(a):.1f} {y - r * cos(a):.1f}" for a in (-.9, -.45, 0, .45, .9)), 1.3, S) + dot(x, y, 4) + "".join(dot(x + r * q * 1.1 * sin(a), y - r * q * cos(a), 4, Y, f' stroke="{I}"') for a, q in ((-.7, .8), (.2, .6), (.65, .9)))
def threads(x0, x1, y, n=7, spread=30):
    return "".join(curve(lambda t, k=k: y + spread * k * sin(pi * min(1, t * 1.05) * .55) * (1 + .12 * sin(5 * t + 9 * k)), x0, x1, 1.3) for k in [2 * i / (n - 1) - 1 for i in range(n)])

def drift():
    w = recording(10, 480, 96, 34) + now(486, 20, 168)
    for i, (y, depth) in enumerate(((44, .72), (78, .5), (112, .86), (146, .38))):
        w += curve(lambda t, y=y, d=depth, i=i: y + 13 * sin(2 * pi * t + i), 486 - 470 * depth, 478, 1.6)
        x = 486 - 470 * depth * .8
        w += dot(x, y + 13 * sin(2 * pi * .19 + i), 8, Y, f' stroke="{I}" stroke-width="1.2"')
    return w
def halo():
    w = floor(170, 0, 500)
    for x, h in ((60, .75), (155, 1), (250, .8), (345, .62), (440, .45)):
        w += "".join(curve(lambda t, h=h, q=q: 170 - 118 * h * q * math.exp(-((t - .5) * 5) ** 2), x - 14 - 38 * (1.05 - q), x + 14 + 38 * (1.05 - q), 1.2, S) for q in (.35, .55, .75))
        w += line(f"M{x} 170V{170 - 140 * h}", 3)
    return w
def tide():
    w = "".join(curve(lambda t, y=y, i=i: y - 16 * math.exp(-(((t - .22 - .13 * i) * 7) ** 2)), 60, 490, 1.8) for i, y in enumerate((158, 126, 94, 62)))
    return w + arrow(154, 166, 356, 26, 1.4, S) + text(2, 162, "lows", 14, "start", 400) + text(2, 66, "highs", 14, "start", 400)
def afterimage():
    shape = lambda t: 118 * (math.exp(-((t - .3) * 9) ** 2) * .95 + math.exp(-((t - .62) * 6) ** 2) * .55)
    w = ""
    for k in range(5, -1, -1):
        w += curve(lambda t, k=k: 170 - 15 * k * .7 - shape(t) * (1 - .09 * k), 14 + 30 * k, 330 + 30 * k, 2.2 if k == 0 else 1.3, I if k == 0 else S, extra=f' opacity="{1 - .12 * k:.2f}"')
    return w + arrow(352, 150, 486, 108, 1.4, S) + text(414, 160, "older", 14, "middle", 400)

def around(d, x, y):
    """How far a closed outline is from a point inside it, in 360 directions."""
    n = [float(v) for v in re.findall(r"-?[\d.]+", d)]
    here, handle, seen = n[:2], n[2:4], []
    for k in range(4, len(n), 4):
        there, end = n[k:k + 2], n[k + 2:k + 4]
        for i in range(200):
            t = i / 200; u = 1 - t
            a, b = (u ** 3 * p + 3 * u * u * t * q + 3 * u * t * t * r + t ** 3 * w for p, q, r, w in zip(here, handle, there, end))
            seen.append((math.atan2(b - y, a - x) % (2 * pi), math.hypot(a - x, b - y)))
        here, handle = end, [2 * e - h for e, h in zip(end, there)]
    seen.sort()
    seen = [(seen[-1][0] - 2 * pi, seen[-1][1])] + seen + [(seen[0][0] + 2 * pi, seen[0][1])]
    def reach(a):
        k = next(k for k, (b, _) in enumerate(seen) if b > a)
        (a0, r0), (a1, r1) = seen[k - 1:k + 1]
        return r0 + (r1 - r0) * (a - a0) / (a1 - a0)
    return [reach(pi * k / 180) for k in range(360)]

def cover():
    """The nebula of the drawings, alone and larger, with lines between its two outlines and inside them."""
    far, near, w = around(OUTER, 430, 162), around(INNER, 430, 162), ""
    rings = [[b + (a - b) * (1 - k / 5) for a, b in zip(far, near)] for k in range(6)] + [[b * part for b in near] for part in (.72, .45, .2)]
    for ring in rings: w += through([(258 + .84 * r * cos(pi * i / 180), 92 + .84 * r * sin(pi * i / 180)) for i, r in enumerate(ring + ring[:1])], 1.1)
    return f'<svg viewBox="0 0 500 180" aria-hidden="true">{w}</svg>'
