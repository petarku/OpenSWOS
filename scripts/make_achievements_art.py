#!/usr/bin/env python3
"""make_achievements_art.py -- the achievements mod's list screen art, compiled in (both targets).

    scripts/make_achievements_art.py [--check]

Reads the art pack in bin/mods/achievements/art/ (indexed PNGs, ONE 16-colour palette:
palette.json; the layout and the font in manifest.json) and writes src/achievements_art.inc:
the palette as Amiga $0RGB words, the empty list screen (320x256), the two row parts (304x34),
the 32x32 badges (unlocked and locked, in the manifest's order) as packed nibbles -- two pixels a
byte, the left one in the high nibble, each a palette index 0..15 -- and the 5x7 font's glyphs
(normal and bold) as a bit row each. src/mod_achievements.c draws a page from them.

It also checks itself: it draws the pack's three example pages from the same parts, the way the
game does (achievements in the manifest's order, five a page; the unlocked ones are read off
the example's STATUS column), and FAILS unless each equals its example pixel for pixel.

The output is COMMITTED (a build needs no Python): run this again after changing the art, and
commit what it writes. --check only checks (and that the .inc is up to date).
"""
import json
import os
import sys

from PIL import Image

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(REPO, "bin", "mods", "achievements", "art")
OUT = os.path.join(REPO, "src", "achievements_art.inc")


def load(name, size=None):
    im = Image.open(os.path.join(ART, name))
    if im.mode != "P":
        sys.exit(f"{name}: not an indexed PNG ({im.mode})")
    if size and im.size != size:
        sys.exit(f"{name}: {im.size}, {size} expected")
    w, h = im.size
    px = list(im.tobytes())
    if max(px) > 15:
        sys.exit(f"{name}: colour {max(px)} past 15")
    return w, h, px


def check_palette(name, pal_rgb):
    im = Image.open(os.path.join(ART, name))
    p = im.getpalette()[:48]
    for i in range(16):
        if tuple(p[i * 3:i * 3 + 3]) != pal_rgb[i]:
            sys.exit(f"{name}: palette entry {i} {tuple(p[i*3:i*3+3])}, palette.json has {pal_rgb[i]}")


def main():
    check = "--check" in sys.argv
    with open(os.path.join(ART, "manifest.json"), encoding="utf-8") as f:
        man = json.load(f)
    with open(os.path.join(ART, "palette.json"), encoding="utf-8") as f:
        pal = json.load(f)
    pal_rgb = [tuple(e["rgb"]) for e in pal]
    amiga = [int(e["amiga"][1:], 16) for e in pal]
    lay = man["layout_list_screen"]
    fnt = man["font"]
    achs = man["achievements"]

    bg = load("achievements_list_background_320x256.png", (320, 256))
    rw, rh = lay["row_size"]
    row_on = load("row_unlocked_304x34.png", (rw, rh))
    row_off = load("row_locked_304x34.png", (rw, rh))
    icons = []
    for a in achs:
        base = os.path.basename(a["icon"])
        icons.append((load("icons/" + base, (32, 32)),
                      load("icons/" + base.replace(".png", "_locked.png"), (32, 32))))
    for n in ("achievements_list_background_320x256.png", "row_unlocked_304x34.png", "font_5x7_sheet.png"):
        check_palette(n, pal_rgb)

    # the font: glyph bits, top row first, bit 7 the leftmost column
    sw, sh, sheet = load("font_5x7_sheet.png")
    chars = fnt["chars_in_order"]
    cw, ch = fnt["cell"]
    per = fnt["cells_per_row"]
    gw, gh = fnt["glyph_size"]
    bold_w = fnt["bold_glyph_width"]
    ink = fnt["drawn_in_colour"]

    def glyphs(section_y, width):
        out = []
        for i, c in enumerate(chars):
            x0, y0 = (i % per) * cw, section_y + (i // per) * ch
            rows = []
            for y in range(gh):
                bits = 0
                for x in range(width):
                    if sheet[(y0 + y) * sw + x0 + x] == ink:
                        bits |= 0x80 >> x
                rows.append(bits)
            out.append(rows)
        return out

    normal = glyphs(fnt["normal_section_y"], gw)
    bold = glyphs(fnt["bold_section_y"], bold_w)

    # ---- the page, drawn as src/mod_achievements.c draws it ----
    def text(img, x, y, s, colour, is_bold):
        g, adv = (bold, fnt["advance_bold"]) if is_bold else (normal, fnt["advance_normal"])
        for dx, dy, col in ((1, 1, 1), (0, 0, colour)):
            cx = x
            for c in s:
                k = chars.find(c)
                if k >= 0:
                    for r, bits in enumerate(g[k]):
                        for b in range(8):
                            if bits & (0x80 >> b):
                                px, py = cx + b + dx, y + r + dy
                                if 0 <= px < 320 and 0 <= py < 256:
                                    img[py * 320 + px] = col
                cx += adv

    def blit(img, part, x, y):
        w, h, p = part
        for j in range(h):
            for i in range(w):
                v = p[j * w + i]
                if v:
                    img[(y + j) * 320 + x + i] = v

    per_page = lay["rows_per_page"]
    pages = (len(achs) + per_page - 1) // per_page
    inr = lay["in_row"]

    def page(n, done):
        img = list(bg[2])
        for slot in range(per_page):
            k = n * per_page + slot
            if k >= len(achs):
                break
            x, y = lay["row_x"], lay["row_first_y"] + lay["row_step_y"] * slot
            on = done[k]
            blit(img, row_on if on else row_off, x, y)
            blit(img, icons[k][0 if on else 1], x + inr["icon"][0], y + inr["icon"][1])
            nt, dt = inr["name_text"], inr["description_text"]
            text(img, x + nt["xy"][0], y + nt["xy"][1], achs[k]["name"][:nt["max_chars"]],
                 nt["colour_unlocked"] if on else nt["colour_locked"], True)
            text(img, x + dt["xy"][0], y + dt["xy"][1], achs[k]["description"][:dt["max_chars"]],
                 dt["colour_unlocked"] if on else dt["colour_locked"], False)
        c, p = lay["unlocked_count_text"], lay["page_text"]
        text(img, c["xy"][0], c["xy"][1], "UNLOCKED %d/%d" % (sum(done), len(achs)), c["colour"], True)
        text(img, p["xy"][0], p["xy"][1], "PAGE %d/%d" % (n + 1, pages), p["colour"], False)
        return img

    # which are unlocked in the examples: a row's STATUS cell is the unlocked part's there
    sx = lay["row_x"] + 260
    done = [0] * len(achs)
    examples = []
    for n in range(pages):
        name = "achievements_list_example_page%d_320x256.png" % (n + 1)
        if not os.path.exists(os.path.join(ART, name)):
            continue
        ex = load(name, (320, 256))
        examples.append((n, name, ex))
        for slot in range(per_page):
            k = n * per_page + slot
            if k < len(achs):
                y = lay["row_first_y"] + lay["row_step_y"] * slot + rh // 2
                done[k] = 1 if ex[2][y * 320 + sx] == row_on[2][(rh // 2) * rw + 260] else 0
    bad = 0
    for n, name, ex in examples:
        img = page(n, done)
        diff = sum(1 for a, b in zip(img, ex[2]) if a != b)
        print(f"{name}: {'equal' if not diff else '%d pixels differ' % diff}")
        bad += diff != 0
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
        back = [b & 15 for b in out for _ in range((b >> 4) + 1)]
        if back != list(px):
            sys.exit("rle: does not read back")
        return out

    def c_bytes(name, data, comment):
        lines = [f"/* {comment} */", f"static const uint8_t {name}[{len(data)}] = {{"]
        for i in range(0, len(data), 24):
            lines.append("    " + ",".join("0x%02x" % b for b in data[i:i + 24]) + ",")
        lines.append("};")
        return lines

    o = ["/* GENERATED by scripts/make_achievements_art.py from bin/mods/achievements/art/ -- do not edit",
         " * by hand. The achievements list screen's art: the pack's palette indices 0..15 in runs,",
         " * a byte each -- (length - 1) << 4 | colour, left to right, top to bottom (the Amiga's room:",
         " * a fifth of the pixels' size). src/mod_achievements.c draws a page from it. */", ""]
    o.append("enum { kArtRowW = %d, kArtRowH = %d, kArtIcon = 32, kArtGlyphs = %d, kArtGlyphH = %d };"
             % (rw, rh, len(chars), gh))
    o.append("enum { kArtAdvance = %d, kArtAdvanceBold = %d };" % (fnt["advance_normal"], fnt["advance_bold"]))
    o.append('static const char kArtChars[] = "%s";' % chars.replace("\\", "\\\\").replace('"', '\\"'))
    # The screen is drawn in the MENUS' OWN 16 colours (SWOS2.s menuPalette: the buttons', the
    # text's), so it needs no palette of its own on any Amiga: each of the pack's colours is one of
    # them, chosen by eye (2026-11-30, with the user) -- nearly the nearest, but black stays black
    # (menu 0), the green buttons keep a light frame (menu 1 round menu 14) and the red bar is the
    # menus' red. The pack's palette.json stays the art's own, for drawing it.
    menu = [0x0001, 0x0AAB, 0x0FFF, 0x0102, 0x0621, 0x0A40, 0x0F71, 0x0667,
            0x0204, 0x0445, 0x0F00, 0x000F, 0x0702, 0x088F, 0x0380, 0x0FF0]
    by_eye = [0, 0, 2, 1, 7, 8, 9, 10, 12, 1, 14, 5, 15, 6, 11, 4]
    o.append("/* each of the pack's colours as one of the menus' own 16 (SWOS2.s menuPalette), by eye:")
    for i in range(16):
        o.append(" *   %2d %s -> menu %2d $%03X  (%s)" % (i, pal[i]["amiga"], by_eye[i], menu[by_eye[i]], pal[i]["role"]))
    o.append(" */")
    o.append("static const uint8_t kAchMenuColour[16] = { " + ", ".join(str(v) for v in by_eye) + " };")
    o.append("")
    o += c_bytes("kArtBackground", rle(bg[2]), "the empty list screen, 320x256")
    o += c_bytes("kArtRowOn", rle(row_on[2]), "an unlocked row (DONE), 0 clear")
    o += c_bytes("kArtRowOff", rle(row_off[2]), "a locked row (LOCKED), 0 clear")
    allicons, starts = bytearray(), []
    for on, off in icons:
        for part in (on, off):
            starts.append(len(allicons))
            allicons += rle(part[2])
    o += c_bytes("kArtIcons", allicons, "per achievement (the manifest's order) its badge, then its locked one; 0 clear")
    o.append("/* where each of them starts in kArtIcons (badge 2k, locked 2k + 1) */")
    o.append("static const uint16_t kArtIconAt[%d] = { %s };" % (len(starts), ", ".join(str(v) for v in starts)))
    o += c_bytes("kArtFont", bytes(b for g in normal for b in g), "the 5x7 font, a byte a row (bit 7 the left)")
    o += c_bytes("kArtFontBold", bytes(b for g in bold for b in g), "its bold, 6x7")
    o.append("")
    text_out = "\n".join(o)
    if check:
        cur = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if cur.replace("\r\n", "\n") != text_out:
            sys.exit(f"{OUT} is out of date: run scripts/make_achievements_art.py")
        print("up to date")
        return
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(text_out)
    print(f"wrote {OUT}: {len(achs)} badges, {len(chars)} glyphs")
    print("order:", ", ".join(a["id"] for a in achs))


if __name__ == "__main__":
    main()
