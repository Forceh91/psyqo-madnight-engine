#!/usr/bin/env python3
"""Bake a TTF/OTF (plus optional PNG icons) into a FONTBIN file.

Glyphs are 1 or 2 bits per pixel, packed as 4 or 2 planes of one 4bpp texture; a CLUT
per plane selects which glyphs a sprite draws. The format is documented in
docs-site/docs/guides/fontbin.md.

    python3 tools/font_baker.py DejaVuSans.ttf 12 -o cdrom/assets/ui.fontbin \
        --preview ui-preview.png

Extra glyphs (button icons and so on) are PNGs given as CODEPOINT=PATH. Any
pixel with alpha >= 128 (or, without alpha, luminance >= 128) is "on".

    --icon 0xE000=icons/cross.png --icon 0xE001=icons/circle.png
"""

import argparse
import struct
import sys

from fontTools.ttLib import TTFont
from PIL import Image, ImageFont

MAGIC = b"FNTB"
VERSION = 1
ATLAS_WIDTH = 256  # one texture page wide at 4bpp, so every glyph fits a sprite's UVs
HEADER = struct.Struct("<4sBBHHHBBH")
GLYPH = struct.Struct("<BBBBbbBB")


def parse_ranges(text):
    codepoints = set()
    for part in text.split(","):
        part = part.strip()
        if not part:
            continue
        if "-" in part:
            lo, hi = part.split("-", 1)
            codepoints.update(range(int(lo, 0), int(hi, 0) + 1))
        else:
            codepoints.add(int(part, 0))
    return codepoints


def quantize(mask, bpp, threshold):
    """mask: 'L' image. Returns a list of rows of levels 0..(2**bpp - 1)."""
    levels = (1 << bpp) - 1
    rows = []
    for y in range(mask.height):
        row = []
        for x in range(mask.width):
            a = mask.getpixel((x, y))
            if bpp == 1:
                row.append(1 if a >= threshold else 0)
            else:
                row.append(min(levels, (a * levels + 127) // 255))
        rows.append(row)
    return rows


def trim(rows):
    """Crop to the bounding box of non-zero pixels. Returns (rows, dx, dy)."""
    ys = [y for y, r in enumerate(rows) if any(r)]
    if not ys:
        return [], 0, 0
    xs = [x for r in rows for x, v in enumerate(r) if v]
    x0, x1, y0, y1 = min(xs), max(xs) + 1, ys[0], ys[-1] + 1
    return [r[x0:x1] for r in rows[y0:y1]], x0, y0


def render_ttf_glyph(font, ch, bpp, threshold):
    mask, (ox, oy) = font.getmask2(ch, mode="L", anchor="la")
    img = Image.new("L", mask.size)
    img.putdata(list(mask))
    rows, dx, dy = trim(quantize(img, bpp, threshold))
    advance = round(font.getlength(ch))
    return rows, ox + dx, oy + dy, advance


def render_icon(path, bpp, threshold, ascent):
    src = Image.open(path)
    if src.mode in ("RGBA", "LA") or "transparency" in src.info:
        mask = src.convert("RGBA").getchannel("A")
    else:
        mask = src.convert("L")
    rows, dx, dy = trim(quantize(mask, bpp, threshold))
    h = len(rows)
    w = len(rows[0]) if rows else 0
    # Sit the icon on the baseline, one pixel of space either side.
    return rows, 1, ascent - h, w + 2


def pack_into(glyphs, order, height, planes):
    """Shelf-pack into `planes` planes of ATLAS_WIDTH x height. False if it does not fit."""
    plane = x = y = shelf = 0
    for cp in order:
        g = glyphs[cp]
        h = len(g["rows"])
        w = len(g["rows"][0]) if h else 0
        if w == 0:
            g["u"] = g["v"] = g["plane"] = 0
            continue
        if x + w > ATLAS_WIDTH:
            x, y, shelf = 0, y + shelf, 0
        if y + h > height:
            plane, x, y, shelf = plane + 1, 0, 0, 0
            if plane == planes:
                return False
        g["u"], g["v"], g["plane"] = x, y, plane
        x += w
        shelf = max(shelf, h)
    return True


def pack(glyphs, planes):
    """Smallest height whose `planes` planes hold every glyph."""
    order = sorted(glyphs, key=lambda cp: (-len(glyphs[cp]["rows"]), cp))
    for cp in order:
        if glyphs[cp]["rows"] and len(glyphs[cp]["rows"][0]) > ATLAS_WIDTH:
            raise SystemExit(f"glyph U+{cp:04X} is wider than the atlas")
    tallest = max((len(g["rows"]) for g in glyphs.values()), default=1)
    for height in range(max(tallest, 1), 257):
        if pack_into(glyphs, order, height, planes):
            return height
    raise SystemExit("glyphs do not fit one 256x256 texture page; use a smaller size or fewer glyphs")


def check_s8(name, cp, v):
    if not -128 <= v <= 127:
        raise SystemExit(f"U+{cp:04X}: {name} {v} does not fit int8")
    return v


def check_u8(name, cp, v):
    if not 0 <= v <= 255:
        raise SystemExit(f"U+{cp:04X}: {name} {v} does not fit uint8")
    return v


def build(args):
    font = ImageFont.truetype(args.font, args.size)
    ascent, descent = font.getmetrics()
    line_height = args.line_height or (ascent + descent)

    codepoints = parse_ranges(args.chars)
    cmap = TTFont(args.font, fontNumber=0).getBestCmap()
    glyphs = {}
    missing = []
    for cp in sorted(codepoints):
        ch = chr(cp)
        # A codepoint the font lacks would render as its .notdef box: skip it instead.
        if cp not in cmap:
            missing.append(cp)
            continue
        rows, xo, yo, adv = render_ttf_glyph(font, ch, args.bpp, args.threshold)
        glyphs[cp] = dict(rows=rows, x=xo, y=yo, advance=adv)
    for spec in args.icon:
        cp_text, path = spec.split("=", 1)
        cp = int(cp_text, 0)
        rows, xo, yo, adv = render_icon(path, args.bpp, args.threshold, ascent)
        glyphs[cp] = dict(rows=rows, x=xo, y=yo, advance=adv)
    if missing:
        print("skipped (not in font): " + " ".join(f"U+{c:04X}" for c in missing), file=sys.stderr)
    if len(glyphs) > 0xFFFF or max(glyphs) > 0xFFFF:
        raise SystemExit("codepoints must be in the BMP (<= 0xFFFF)")

    planes = 4 // args.bpp
    height = pack(glyphs, planes)

    # One 4bpp texture holding `planes` independent atlases, each in its own bpp-wide slice of
    # the 4-bit index. A per-plane CLUT that only looks at that slice picks the plane at draw time.
    atlas = [[0] * ATLAS_WIDTH for _ in range(height)]
    for g in glyphs.values():
        shift = g["plane"] * args.bpp
        for dy, row in enumerate(g["rows"]):
            for dx, lv in enumerate(row):
                atlas[g["v"] + dy][g["u"] + dx] |= lv << shift

    cps = sorted(glyphs)
    out = bytearray(HEADER.pack(MAGIC, VERSION, args.bpp, len(cps), ATLAS_WIDTH, height,
                                check_u8("lineHeight", 0, line_height),
                                check_u8("baseline", 0, ascent), 0))
    for cp in cps:
        out += struct.pack("<H", cp)
    while len(out) % 4:
        out.append(0)
    for cp in cps:
        g = glyphs[cp]
        h = len(g["rows"])
        w = len(g["rows"][0]) if h else 0
        out += GLYPH.pack(g["u"], g["v"], w, h,
                          check_s8("xOffset", cp, g["x"]), check_s8("yOffset", cp, g["y"]),
                          check_u8("advance", cp, g["advance"]), g["plane"])
    # Atlas: plain 4bpp texture data, row-major, left pixel in the low nibble. Uploads as is.
    for row in atlas:
        for x in range(0, ATLAS_WIDTH, 2):
            out.append(row[x] | (row[x + 1] << 4))

    with open(args.output, "wb") as f:
        f.write(out)
    print(f"{args.output}: {len(cps)} glyphs in {planes} planes of {args.bpp}bpp, "
          f"4bpp texture {ATLAS_WIDTH}x{height} ({ATLAS_WIDTH * height // 2} bytes, "
          f"{ATLAS_WIDTH // 4}x{height} in VRAM), "
          f"file {len(out)} bytes, lineHeight {line_height}, baseline {ascent}")
    return bytes(out)


# Reader + layout, used for the preview so that it is drawn from the file, not from the
# in-memory tables the writer built.
def read_fontbin(data):
    magic, version, bpp, count, aw, ah, line_height, baseline, _ = HEADER.unpack_from(data, 0)
    if magic != MAGIC or version != VERSION:
        raise SystemExit("not a FONTBIN v1 file")
    off = HEADER.size
    cps = list(struct.unpack_from(f"<{count}H", data, off))
    off += 2 * count
    off = (off + 3) & ~3
    glyphs = {}
    for cp in cps:
        glyphs[cp] = GLYPH.unpack_from(data, off)
        off += GLYPH.size
    atlas = []
    for y in range(ah):
        row = []
        for x in range(aw // 2):
            b = data[off]
            off += 1
            row.extend((b & 15, b >> 4))
        atlas.append(row)
    if off != len(data):
        raise SystemExit(f"trailing bytes: read {off} of {len(data)}")
    return dict(bpp=bpp, line_height=line_height, baseline=baseline, glyphs=glyphs,
                atlas=atlas, cps=cps)


def preview(data, path, text, scale):
    f = read_fontbin(data)
    levels = (1 << f["bpp"]) - 1
    lines = text.split("\n")
    width = 320
    img = Image.new("RGB", (width, f["line_height"] * (len(lines) + 1) + 8 + 70), (24, 24, 40))
    px = img.load()
    y = 4
    colours = [(255, 255, 255), (120, 220, 120), (255, 200, 80)]
    for li, line in enumerate(lines):
        x = 4
        for ch in line:
            g = f["glyphs"].get(ord(ch), f["glyphs"].get(ord("?")))
            u, v, w, h, xo, yo, adv, plane = g
            c = colours[li % len(colours)]
            for dy in range(h):
                for dx in range(w):
                    # What the plane's CLUT does: look only at this plane's bits.
                    lv = (f["atlas"][v + dy][u + dx] >> (plane * f["bpp"])) & levels
                    X, Y = x + xo + dx, y + yo + dy
                    if lv and 0 <= X < width and 0 <= Y < img.height:
                        bg = px[X, Y]
                        px[X, Y] = tuple((bg[k] * (levels - lv) + c[k] * lv) // levels for k in range(3))
            x += adv
        y += f["line_height"]
    # The atlas itself, below the sample text.
    y += 4
    for ay, row in enumerate(f["atlas"]):
        for ax, lv in enumerate(row):
            if ay + y < img.height and ax < width:
                g = 255 * lv // 15
                px[ax, ay + y] = (g, g, g) if lv else (50, 40, 40)
    img = img.crop((0, 0, width, min(img.height, y + len(f["atlas"]))))
    img = img.resize((img.width * scale, img.height * scale), Image.NEAREST)
    img.save(path)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("font", help="TTF/OTF file")
    p.add_argument("size", type=int, help="pixel size passed to the rasteriser")
    p.add_argument("-o", "--output", required=True)
    p.add_argument("--bpp", type=int, choices=(1, 2), default=1)
    p.add_argument("--chars", default="0x20-0x7E",
                   help="codepoints, e.g. '0x20-0x7E,0xC0-0xFF' (default printable ASCII)")
    p.add_argument("--icon", action="append", default=[], metavar="CODEPOINT=PNG")
    p.add_argument("--threshold", type=int, default=128,
                   help="coverage at or above this is 'on' in 1bpp mode (default 128)")
    p.add_argument("--line-height", type=int, default=0, help="override the font's line height")
    p.add_argument("--preview", help="write a PNG drawn back from the output file")
    p.add_argument("--preview-text", default="The quick brown fox jumps\nover the lazy dog. 0123456789\n!?@#$%&*()[]{}<>+-=/\\\"'")
    p.add_argument("--preview-scale", type=int, default=3)
    args = p.parse_args()
    data = build(args)
    if args.preview:
        preview(data, args.preview, args.preview_text, args.preview_scale)


if __name__ == "__main__":
    main()
