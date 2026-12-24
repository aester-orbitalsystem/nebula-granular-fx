"""Turns the English manual into another language: every sentence of the page is looked up in a table of that language."""
import re

BLOCKS = re.compile(r"(<!--.*?-->|<script.*?</script>|<[^>]+>)", re.S)
INLINE = re.compile(r'<(/?)(b|kbd|a)(?=[ >])( class="link")?[^>]*>')
SAID = re.compile(r'((?:aria-label|alt)=")([^"]+)(")')


def translate(page, table, plain):
    """`plain` turns what needs no table, such as a range, or gives None. Returns the page, what is missing, and what is not used."""
    missing, used = [], set()

    def say(words):
        core = words.strip()
        whole = re.fullmatch(r"<b>([^<]*)</b>", core)
        if whole: core = whole[1]
        if core in table: used.add(core); new = table[core]
        elif not re.search(r"[a-z]", re.sub(r"<[^>]+>|&\w+;", "", core)): return words
        elif (new := plain(core)) is None: missing.append(core); return words
        return words.replace(core, new, 1)

    out, run, open_tags = [], "", []
    def flush():
        nonlocal run
        if run: out.append(say(run) if re.sub(r"<[^>]+>", "", run).strip() else run)
        run = ""
    parts = BLOCKS.split(page)
    for i, part in enumerate(parts):
        tag = INLINE.fullmatch(part)
        # A page number, and a link that is not in a sentence, stand on their own.
        inline = tag and (tag[2] in ("b", "kbd") or tag[3]) if tag and not tag[1] else tag and open_tags and open_tags[-1] == tag[2]
        if tag and not tag[1] and tag[2] == "b" and re.fullmatch(r"\d*", parts[i + 1]): inline = False
        if inline:
            open_tags.append(tag[2]) if not tag[1] else open_tags.pop()
            run += part
        elif part.startswith("<"):
            flush()
            out.append(SAID.sub(lambda m: m[1] + say(m[2]) + m[3], part))
        else: run += part
    flush()
    return "".join(out), sorted(set(missing), key=missing.index), sorted(table.keys() - used)


def table(path):
    """English => translation, one sentence on each line."""
    lines = [l for l in path.read_text().splitlines() if l and not l.startswith("# ")]
    return {a: unbroken(b) for a, b in (l.split(" => ", 1) for l in lines)}


def unbroken(words):
    """Spaces that never end a line: before French punctuation, and between a number and its unit."""
    words = re.sub(r" (?=[:;?!»%])|(?<=«) ", "\u00a0", words)
    return re.sub(r"(?<=\d) (?=(?:ms|s|dB|k?Hz|st|BARS?|FX)\b)|(?<=\bÀ) (?=\d)", "\u00a0", words)


def french(words):
    if words.startswith(("Version ", "p. ")) or re.fullmatch(r"[+−±×]? ?[\d.]+ (ms|s|dB|k?Hz|st)", words): return words
    if words.endswith(", drawn"): return words[:-7].upper() + ", dessin"
    if re.fullmatch(r"[^a-z]*(?:\d (?:ms|s|k?Hz|st|dB) )?to .*|silence to .*", words) or re.fullmatch(r"[^a-z]*(ms|s|Hz|dB|st) to .*", words) or words.startswith("0, then "):
        return words.replace(" to ", " à ").replace("0, then", "0, puis")
    return None
