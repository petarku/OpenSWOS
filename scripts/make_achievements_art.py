#!/usr/bin/env python3
"""make_achievements_art.py -- the achievements mod's list screen art, compiled in (both targets).

    scripts/make_achievements_art.py [--check]

Reads the art pack in bin/mods/achievements/art/ (indexed PNGs drawn in the MENUS' OWN 16 colours,
in their order -- palette.json, index n = menu colour n, SWOS2.s menuPalette -- 0 see-through
everywhere; the layout, the row states and the 5x7 font in manifest.json) and writes
src/achievements_art.inc: the list screen's parts (320x256 background, the 304x34 rows
unlocked / NEW / locked, the 32x32 badges unlocked and locked, in the manifest's order) as runs of
one colour -- a byte each, (length - 1) << 4 | colour -- the font's glyphs (normal and bold) as a
bit row each, and the colours the code needs (text per row state, the shadow, NEXT PAGE's button
for PREV PAGE). src/mod_achievements.c draws a page from it.

It checks itself: it draws each of the pack's example pages from the same parts, the way the game
does -- which achievement and state each slot shows is read off the example (its badge, its STATUS
cell), the count off UNLOCKED n -- and FAILS unless each equals its example pixel for pixel.

The output is COMMITTED (a build needs no Python): run this again after changing the art, and
commit what it writes. --check only checks (and that the .inc is up to date).
"""
import json
import os
import re
import sys

from PIL import Image

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(REPO, "bin", "mods", "achievements", "art")
OUT = os.path.join(REPO, "src", "achievements_art.inc")

# SWOS2.s menuPalette: the menus' 16 colours, which the pack must be drawn in
MENU = [0x0001, 0x0AAB, 0x0FFF, 0x0102, 0x0621, 0x0A40, 0x0F71, 0x0667,
        0x0204, 0x0445, 0x0F00, 0x000F, 0x0702, 0x088F, 0x0380, 0x0FF0]
W, H = 320, 256


def load(name, size=None):
    im = Image.open(os.path.join(ART, name))
    if im.mode != "P":
        sys.exit(f"{name}: not an indexed PNG ({im.mode})")
    if size and im.size != size:
        sys.exit(f"{name}: {im.size}, {size} expected")
    px = list(im.tobytes())
    if max(px) > 15:
        sys.exit(f"{name}: colour {max(px)} past 15")
    return im.size[0], im.size[1], px


def main():
    check = "--check" in sys.argv
    with open(os.path.join(ART, "manifest.json"), encoding="utf-8") as f:
        man = json.load(f)
    with open(os.path.join(ART, "palette.json"), encoding="utf-8") as f:
        pal = json.load(f)
    amiga = [int(e["amiga"][1:], 16) for e in pal]
    if amiga != MENU:
        sys.exit("palette.json is not the menus' 16 colours in their order: "
                 + " ".join("$%03X" % v for v in amiga))
    lay, fnt, achs, states = man["layout_list_screen"], man["font"], man["achievements"], man["row_states"]

    bg = load("achievements_list_background_320x256.png", (W, H))
    rw, rh = lay["row_size"]
    rows = {s: load(os.path.basename(states[s]["row"]), (rw, rh)) for s in ("unlocked", "new", "locked")}
    icons = []
    for a in achs:
        base = os.path.basename(a["icon"])
        icons.append((load("icons/" + base, (32, 32)),
                      load("icons/" + base.replace(".png", "_locked.png"), (32, 32))))
    m = re.search(r"colour (\d+)", fnt["shadow"])
    shadow = int(m.group(1)) if m else 1

    # the font: glyph bits, top row first, bit 7 the leftmost column
    sw, sh, sheet = load("font_5x7_sheet.png")
    chars = fnt["chars_in_order"]
    cw, ch = fnt["cell"]
    per = fnt["cells_per_row"]
    gw, gh = fnt["glyph_size"]

    def glyphs(section_y, width):
        out = []
        for i in range(len(chars)):
            x0, y0 = (i % per) * cw, section_y + (i // per) * ch
            out.append([sum(0x80 >> x for x in range(width)
                            if sheet[(y0 + y) * sw + x0 + x] == fnt["drawn_in_colour"]) for y in range(gh)])
        return out

    normal = glyphs(fnt["normal_section_y"], gw)
    bold = glyphs(fnt["bold_section_y"], fnt["bold_glyph_width"])

    # NEXT PAGE's button, for PREV PAGE (drawn by the code in its colours, the same gap left of it)
    nx0, ny0, nx1, ny1 = lay["next_page_button"]
    frame, fill = bg[2][ny0 * W + nx0], bg[2][(ny0 + 1) * W + nx0 + 1]

    # ---- the page, drawn as src/mod_achievements.c draws it ----
    def text(img, x, y, s, colour, is_bold):
        g, adv = (bold, fnt["advance_bold"]) if is_bold else (normal, fnt["advance_normal"])
        for d, col in ((1, shadow), (0, colour)):
            cx = x
            for c in s:
                k = chars.find(c)
                if k >= 0:
                    for r, bits in enumerate(g[k]):
                        for b in range(8):
                            if bits & (0x80 >> b) and 0 <= cx + b + d < W and 0 <= y + r + d < H:
                                img[(y + r + d) * W + cx + b + d] = col
                cx += adv

    def blit(img, part, x, y):
        w, h, p = part
        for j in range(h):
            for i in range(w):
                if p[j * w + i]:
                    img[(y + j) * W + x + i] = p[j * w + i]

    per_page = lay["rows_per_page"]
    pages = (len(achs) + per_page - 1) // per_page
    inr = lay["in_row"]
    nt, dt = inr["name_text"], inr["description_text"]

    def row_y(slot):
        return lay["row_first_y"] + lay["row_step_y"] * slot

    def page(n, slots, done):
        """slots: (achievement, state) a row"""
        img = list(bg[2])
        for slot, (k, st) in enumerate(slots):
            x, y = lay["row_x"], row_y(slot)
            blit(img, rows[st], x, y)
            blit(img, icons[k][1 if st == "locked" else 0], x + inr["icon"][0], y + inr["icon"][1])
            text(img, x + nt["xy"][0], y + nt["xy"][1], achs[k]["name"][:nt["max_chars"]],
                 states[st]["name_colour"], True)
            text(img, x + dt["xy"][0], y + dt["xy"][1], achs[k]["description"][:dt["max_chars"]],
                 states[st]["description_colour"], False)
        c, p = lay["unlocked_count_text"], lay["page_text"]
        text(img, c["xy"][0], c["xy"][1], "UNLOCKED %d/%d" % (done, len(achs)), c["colour"], True)
        text(img, p["xy"][0], p["xy"][1], "PAGE %d/%d" % (n + 1, pages), p["colour"], False)
        return img

    # each example: its slots read off it (the badge says which, the STATUS cell's colour the state),
    # its page number off its name (the NEW example is a first page), its count by trying them
    cell = (rw - 20, rh // 2)
    state_of = {rows[s][2][cell[1] * rw + cell[0]]: s for s in rows}
    if len(state_of) != 3:
        sys.exit("the three rows' STATUS cells are not three colours")
    bad = 0
    for name in sorted(f for f in os.listdir(ART) if f.startswith("achievements_list_example_")):
        ex = load(name, (W, H))[2]
        m = re.search(r"page(\d+)", name)
        n = int(m.group(1)) - 1 if m else 0
        slots = []
        for slot in range(per_page):
            y = row_y(slot)
            st = state_of.get(ex[(y + cell[1]) * W + lay["row_x"] + cell[0]])
            if st is None:
                break
            ix, iy = lay["row_x"] + inr["icon"][0], y + inr["icon"][1]
            badge = [ex[(iy + j) * W + ix + i] for j in range(32) for i in range(32)]
            k = next((k for k, ic in enumerate(icons)
                      if [v if v else badge[i] for i, v in enumerate(ic[1 if st == "locked" else 0][2])] == badge), None)
            if k is None:
                sys.exit(f"{name}: slot {slot}'s badge is none of the pack's")
            slots.append((k, st))
        best = min(((sum(a != b for a, b in zip(page(n, slots, d), ex)), d) for d in range(len(achs) + 1)))
        print(f"{name}: {'equal' if not best[0] else '%d pixels differ' % best[0]}  ({len(slots)} rows: "
              + ", ".join("%s %s" % (achs[k]["id"], st) for k, st in slots) + ")")
        bad += best[0] != 0
    if bad:
        sys.exit("the pages drawn from the parts are not the examples: the layout is not understood")

    # ---- the .inc ----
    def rle(px):
        """runs of one colour: a byte each, (length - 1) << 4 | colour, at most 16 long; read back
        here to be sure"""
        out = bytearray()
        i = 0
        while i < len(px):
            n = 1
            while i + n < len(px) and px[i + n] == px[i] and n < 16:
                n += 1
            out.append((n - 1) << 4 | px[i])
            i += n
        if [b & 15 for b in out for _ in range((b >> 4) + 1)] != list(px):
            sys.exit("rle: does not read back")
        return out

    def c_bytes(name, data, comment):
        lines = [f"/* {comment} */", f"static const uint8_t {name}[{len(data)}] = {{"]
        for i in range(0, len(data), 24):
            lines.append("    " + ",".join("0x%02x" % b for b in data[i:i + 24]) + ",")
        lines.append("};")
        return lines

    o = ["/* GENERATED by scripts/make_achievements_art.py from bin/mods/achievements/art/ -- do not edit",
         " * by hand. The achievements list screen's art, in the menus' own 16 colours (index n = menu",
         " * colour n; 0 see-through), in runs: a byte each, (length - 1) << 4 | colour, left to right,",
         " * top to bottom. src/mod_achievements.c draws a page from it. */", ""]
    o.append("enum { kArtRowW = %d, kArtRowH = %d, kArtIcon = 32, kArtGlyphs = %d, kArtGlyphH = %d };"
             % (rw, rh, len(chars), gh))
    o.append("enum { kArtAdvance = %d, kArtAdvanceBold = %d, kArtShadow = %d };"
             % (fnt["advance_normal"], fnt["advance_bold"], shadow))
    o.append("/* the text's colours: a row's name and line by its state, the count, the page */")
    o.append("enum { kArtNameOn = %d, kArtHowOn = %d, kArtNameNew = %d, kArtHowNew = %d, kArtNameOff = %d, "
             "kArtHowOff = %d, kArtCountColour = %d, kArtPageColour = %d };"
             % (states["unlocked"]["name_colour"], states["unlocked"]["description_colour"],
                states["new"]["name_colour"], states["new"]["description_colour"],
                states["locked"]["name_colour"], states["locked"]["description_colour"],
                lay["unlocked_count_text"]["colour"], lay["page_text"]["colour"]))
    o.append("/* NEXT PAGE's button (PREV PAGE is drawn in its colours) */")
    o.append("enum { kArtButtonFrame = %d, kArtButtonFill = %d };" % (frame, fill))
    o.append('static const char kArtChars[] = "%s";' % chars.replace("\\", "\\\\").replace('"', '\\"'))
    o.append("")
    o += c_bytes("kArtBackground", rle(bg[2]), "the list screen's title, column heads and buttons, 320x256")
    o += c_bytes("kArtRowOn", rle(rows["unlocked"][2]), "an unlocked row (DONE)")
    o += c_bytes("kArtRowNew", rle(rows["new"][2]), "a NEW row: unlocked since the list was last seen (NEW!)")
    o += c_bytes("kArtRowOff", rle(rows["locked"][2]), "a locked row (LOCKED)")
    allicons, starts = bytearray(), []
    for on, off in icons:
        for part in (on, off):
            starts.append(len(allicons))
            allicons += rle(part[2])
    o += c_bytes("kArtIcons", allicons, "per achievement (the manifest's order) its badge, then its locked one")
    o.append("/* where each of them starts in kArtIcons (badge 2k, locked 2k + 1) */")
    o.append("static const uint16_t kArtIconAt[%d] = { %s };" % (len(starts), ", ".join(str(v) for v in starts)))
    o += c_bytes("kArtFont", bytes(b for g in normal for b in g), "the 5x7 font, a byte a row (bit 7 the left)")
    o += c_bytes("kArtFontBold", bytes(b for g in bold for b in g), "its bold, 6x7")
    o.append("")
    text_out = "\n".join(o)
    size = len(rle(bg[2])) + sum(len(rle(rows[s][2])) for s in rows) + len(allicons)
    if check:
        cur = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if cur.replace("\r\n", "\n") != text_out:
            sys.exit(f"{OUT} is out of date: run scripts/make_achievements_art.py")
        print("up to date")
        return
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(text_out)
    print(f"wrote {OUT}: {len(achs)} badges, {len(chars)} glyphs, {size} bytes of art")


if __name__ == "__main__":
    main()
