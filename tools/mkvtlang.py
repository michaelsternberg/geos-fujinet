#!/usr/bin/python3
"""The FujiNet Terminal's languages: their letters' glyphs and keys, for record 5 (apps/term/lang.c).

    mkvtlang.py lang.txt vtlang.h              the C tables
    mkvtlang.py lang.txt preview.png [vt.fnt]  a picture of each language's letters (with Ice-T's ASCII beside them)

lang.txt (apps/term/font/lang.txt): glyphs ("= U+XXXX" and the letter, then 8 rows of 4 dots) and languages ("@ code
Name", then "key letter" lines: the key typed with SELECT for the letter). The tables, for each language in turn:
  lang_codes   the codes, 2 characters each, the list ending with a 0
  lang_menu    the names, for the language menu
  LANGS        how many there are
  lang_counts  how many letters each has (up to LANG_MAX)
  lang_keys    each letter's key (its character: SHIFT's included)
  lang_cps     each letter's Unicode code point
  lang_437s    each letter in IBM PC code page 437 (ANSI BBSes), or its letter without the accent if it hasn't it
  lang_glyphs  each letter's 8 rows, as screen.s's font has them: the 4 dots in both nibbles
"""

import sys
import unicodedata

LANG_MAX = 30
# a sentence in each language for the preview, the letters among Ice-T's ASCII
SAMPLES = {
    "pl": "Zażółć gęślą jaźń. ŻÓŁTA ŁÓDŹ, ĆMA, ŚWIĘTO, NAŃ, ŹLE, Ąą",
    "cs": "Příliš žluťoučký kůň úpěl ďábelské ódy. ČŘŠŽÝÁÍÉĚŮÚŇŤĎ",
    "de": "Grüße aus Österreich: Fußball, Ärger, Übung, schön.",
}


def parse(path):
    glyphs, langs, cur = {}, [], None
    lines = [ln.rstrip("\n") for ln in open(path, encoding="utf-8")]
    i = 0
    while i < len(lines):
        ln = lines[i]
        i += 1
        if not ln.strip() or ln.startswith("#"):
            continue
        if ln.startswith("= "):
            cp, letter = ln[2:].split()
            rows = lines[i:i + 8]
            i += 8
            if len(rows) != 8 or any(len(r) != 4 or set(r) - set("#.") for r in rows):
                raise SystemExit(f"{path}: {letter}: 8 rows of 4 (# or .) wanted")
            glyphs[letter] = (int(cp[2:], 16), [int(r.replace("#", "1").replace(".", "0"), 2) for r in rows])
            cur = None
        elif ln.startswith("@ "):
            code, name = ln[2:].split(None, 1)
            cur = (code, [], name.strip())
            langs.append(cur)
        elif cur is not None:
            key, letter = ln.split()
            if letter not in glyphs:
                raise SystemExit(f"{path}: {cur[0]}: no glyph for {letter}")
            if len(key) != 1 or not (32 < ord(key) < 127):
                raise SystemExit(f"{path}: {cur[0]}: {key!r}: a key is one printable character")
            cur[1].append((key, letter))
        else:
            raise SystemExit(f"{path}: {ln!r}: outside a glyph or a language")
    for code, letters, _ in langs:
        if len(code) != 2 or len(letters) > LANG_MAX:
            raise SystemExit(f"{path}: {code}: a 2-letter code, up to {LANG_MAX} letters")
        keys = [k for k, _ in letters]
        if len(set(keys)) != len(keys):
            raise SystemExit(f"{path}: {code}: a key used twice")
    return glyphs, langs


def cp437(letter):
    """the letter's byte in code page 437, or the letter without its accent (l for the Polish l with a stroke)"""
    try:
        return letter.encode("cp437")[0]
    except UnicodeEncodeError:
        base = {"ł": "l", "Ł": "L"}.get(letter) or unicodedata.normalize("NFD", letter)[0]
        if not base.isascii():
            raise SystemExit(f"{letter}: no code page 437 letter, nor a plain one")
        return ord(base)


def header(glyphs, langs):
    out = ["/* made by tools/mkvtlang.py from apps/term/font/lang.txt: the languages' letters (apps/term/lang.c) */",
           f"#define LANG_TABLE_MAX {LANG_MAX}",
           f"#define LANGS {len(langs)}",
           "static const char lang_codes[] = \"" + "".join(c for c, _, _ in langs) + "\";",
           "static const char *const lang_menu[] = { " + ", ".join(f'"{n}"' for _, _, n in langs) + " };",
           "static const unsigned char lang_counts[] = { " + ", ".join(str(len(l)) for _, l, _ in langs) + " };"]
    keys, cps, rows, ibm = [], [], [], []
    for code, letters, _ in langs:
        for key, letter in letters:
            cp, g = glyphs[letter]
            keys.append(f"'{key}'" if key not in "'\\" else f"'\\{key}'")
            cps.append(f"0x{cp:04x}")
            ibm.append(f"0x{cp437(letter):02x}")
            rows.append("{ " + ", ".join(f"0x{r << 4 | r:02x}" for r in g) + " }, /* " + f"{code} {letter}" + " */")
    out.append("static const unsigned char lang_keys[] = { " + ", ".join(keys) + " };")
    out.append("static const unsigned lang_cps[] = { " + ", ".join(cps) + " };")
    out.append("static const unsigned char lang_437s[] = { " + ", ".join(ibm) + " };")
    out.append("static const unsigned char lang_glyphs[][8] = {")
    out += ["    " + r for r in rows]
    out.append("};")
    return "\n".join(out) + "\n"


def preview(glyphs, langs, out, fnt=None):
    from PIL import Image, ImageDraw
    ascii_rows = None
    if fnt:
        sys.path.insert(0, __import__("os").path.dirname(__file__))
        import mkvtfont
        ascii_rows = mkvtfont.convert(open(fnt, "rb").read())[0]
    scale, cw, ch = 6, 4, 8
    lines = []
    for code, letters, _ in langs:
        lines.append((code, " ".join(l for _, l in letters)))
        if code in SAMPLES:
            lines.append(("", SAMPLES[code]))
        lines.append(None)
    width = max(len(l[1]) for l in lines if l) + 8
    img = Image.new("L", (width * cw * scale, (len(lines) + 1) * ch * scale), 255)
    d = ImageDraw.Draw(img)

    def glyph(x, y, rows):
        for r, bits in enumerate(rows):
            for c in range(4):
                if bits & (8 >> c):
                    d.rectangle([(x * cw + c) * scale, (y * ch + r) * scale,
                                 (x * cw + c + 1) * scale - 1, (y * ch + r + 1) * scale - 1], fill=0)

    def text(x, y, s):
        for i, c in enumerate(s):
            if c in glyphs:
                glyph(x + i, y, glyphs[c][1])
            elif ascii_rows and ord(c) < 128:
                glyph(x + i, y, [b >> 4 for b in ascii_rows[ord(c)]])

    y = 0
    for item in lines:
        if item:
            code, s = item
            text(0, y, code + (":" if code else ""))
            text(4, y, s)
        y += 1
    img.save(out)


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__.split("\n\n")[1])
    glyphs, langs = parse(sys.argv[1])
    if sys.argv[2].endswith(".png"):
        preview(glyphs, langs, sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else None)
    else:
        open(sys.argv[2], "w").write(header(glyphs, langs))


if __name__ == "__main__":
    main()
