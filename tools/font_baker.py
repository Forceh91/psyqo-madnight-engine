#!/usr/bin/env python3
"""Bake a TTF/OTF (plus optional PNG icons) into a FONTBIN file.

Glyphs are 1 or 2 bits per pixel, packed as 4 or 2 planes of one 4bpp texture with a CLUT
per plane selecting which glyphs a sprite draws, or 4bpp with the font's own 16-colour palette
(fill, gradient, outline, shadow, coloured icons). The format is documented in
docs-site/docs/guides/fontbin.md.

    python3 tools/font_baker.py DejaVuSans.ttf 12 -o cdrom/assets/ui.fontbin \
        --preview ui-preview.png

Extra glyphs (button icons and so on) are PNGs given as CODEPOINT=PATH. Any
pixel with alpha >= 128 (or, without alpha, luminance >= 128) is "on".

    --icon 0x80=icons/cross.png --icon 0x81=icons/circle.png

The engine prints one byte per character, so use 0x80 to 0x9F for icons.

A hand-drawn bitmap font is a PNG grid instead of a TTF: one glyph per cell, left to right
then top to bottom, starting at --first. Each glyph is cropped to its ink.

    python3 tools/font_baker.py --grid keys.png --cell 6x8 --first 0x20 -o keys.fontbin

--header also writes the file as a C++ byte array, for a font built into the executable
rather than loaded from the disc (the engine's own system font is made this way).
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


def parse_colour(text):
    text = text.lstrip("#")
    if len(text) != 6:
        raise SystemExit(f"colour {text!r}: expected RRGGBB")
    return tuple(int(text[i:i + 2], 16) for i in (0, 2, 4))


def dilate(ink, r):
    """Set of pixels within Chebyshev distance r of any pixel in `ink`."""
    out = set(ink)
    for (x, y) in ink:
        for dy in range(-r, r + 1):
            for dx in range(-r, r + 1):
                out.add((x + dx, y + dy))
    return out


def render_ttf_glyph_colour(font, ch, args, line_height):
    """4bpp: a glyph as rows of (r, g, b) or None, with optional gradient, outline and shadow."""
    mask, (ox, oy) = font.getmask2(ch, mode="L", anchor="la")
    advance = round(font.getlength(ch)) + args.outline
    ink = {(x + ox, y + oy) for y in range(mask.size[1]) for x in range(mask.size[0])
           if mask.getpixel((x, y)) >= args.threshold}
    if not ink:
        return [], 0, 0, advance
    pixels = {}
    if args.shadow:
        s = args.shadow_offset
        for (x, y) in dilate(ink, args.outline):
            pixels[(x + s, y + s)] = args.shadow
    if args.outline:
        for p in dilate(ink, args.outline):
            pixels[p] = args.outline_colour
    top, bottom = args.fill, args.gradient or args.fill
    for (x, y) in ink:
        t = min(max(y / max(line_height - 1, 1), 0.0), 1.0)
        pixels[(x, y)] = tuple(round(top[k] + (bottom[k] - top[k]) * t) for k in range(3))
    return grid_from_pixels(pixels) + (advance,)


def render_icon_colour(path, ascent):
    src = Image.open(path).convert("RGBA")
    pixels = {(x, y): src.getpixel((x, y))[:3] for y in range(src.height) for x in range(src.width)
              if src.getpixel((x, y))[3] >= 128}
    if not pixels:
        return [], 0, 0, 0
    rows, x0, y0 = grid_from_pixels(pixels)
    return rows, 1, ascent - len(rows), len(rows[0]) + 2


def grid_from_pixels(pixels):
    xs = [x for x, _ in pixels]
    ys = [y for _, y in pixels]
    x0, y0 = min(xs), min(ys)
    rows = [[pixels.get((x, y)) for x in range(x0, max(xs) + 1)] for y in range(y0, max(ys) + 1)]
    return rows, x0, y0


def to_ps1(c):
    """8-bit RGB to a PS1 15-bit colour. Opaque black is 0x8000, since 0x0000 is transparent."""
    v = (c[0] >> 3) | ((c[1] >> 3) << 5) | ((c[2] >> 3) << 10)
    return v or 0x8000


def build_palette(glyphs):
    """Map every colour used to indices 1-15 (0 is transparent). Quantises if there are more."""
    used = sorted({to_ps1(c) for g in glyphs.values() for row in g["rows"] for c in row if c})
    if len(used) <= 15:
        index = {v: i + 1 for i, v in enumerate(used)}
        lookup = lambda c: index[to_ps1(c)]
        palette = [0] + used
    else:
        colours = sorted({c for g in glyphs.values() for row in g["rows"] for c in row if c})
        strip = Image.new("RGB", (len(colours), 1))
        strip.putdata(colours)
        q = strip.quantize(colors=15, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        pal = q.getpalette()[:45]
        idx = [q.getpixel((i, 0)) for i in range(len(colours))]
        index = {c: idx[i] + 1 for i, c in enumerate(colours)}
        lookup = lambda c: index[c]
        palette = [0] + [to_ps1(tuple(pal[i * 3:i * 3 + 3])) for i in range(15)]
        print(f"quantised {len(colours)} colours down to 15", file=sys.stderr)
    palette += [0] * (16 - len(palette))
    return palette, lookup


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
        # The GPU draws a rectangle in pairs of pixels. From an odd u, the second pixel of a pair repeats the
        # first when it would be in the next 16-texel cache line, so every glyph starts at an even u.
        x += x & 1
        # The last column stays empty: a scaled glyph is a quad, whose right edge is at u + w, and 256 does not fit
        # the 8 bits of a texture coordinate.
        if x + w >= ATLAS_WIDTH:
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
        if glyphs[cp]["rows"] and len(glyphs[cp]["rows"][0]) >= ATLAS_WIDTH:
            raise SystemExit(f"glyph U+{cp:04X} is wider than the atlas")
    tallest = max((len(g["rows"]) for g in glyphs.values()), default=1)
    for height in range(max(tallest, 1), 256):
        if pack_into(glyphs, order, height, planes):
            return height
    raise SystemExit("glyphs do not fit one texture page; use a smaller size or fewer glyphs")


def check_s8(name, cp, v):
    if not -128 <= v <= 127:
        raise SystemExit(f"U+{cp:04X}: {name} {v} does not fit int8")
    return v


def check_u8(name, cp, v):
    if not 0 <= v <= 255:
        raise SystemExit(f"U+{cp:04X}: {name} {v} does not fit uint8")
    return v


def parse_cell(text):
    try:
        w, h = (int(v) for v in text.lower().split("x"))
    except ValueError:
        raise argparse.ArgumentTypeError(f"{text!r}: expected WxH")
    if w < 1 or h < 1:
        raise argparse.ArgumentTypeError(f"{text!r}: cell must be at least 1x1")
    return w, h


def grid_glyphs(args):
    """Glyphs cut from a PNG grid: one per cell, left to right then top to bottom from --first.
    Empty cells are skipped, except the space, which gets --space-advance."""
    cw, ch = args.cell
    src = Image.open(args.grid)
    has_alpha = src.mode in ("RGBA", "LA") or "transparency" in src.info
    rgba = src.convert("RGBA")
    mask = rgba.getchannel("A") if has_alpha else src.convert("L")
    columns = args.columns or src.width // cw
    if columns < 1 or columns * cw > src.width:
        raise SystemExit(f"{args.grid}: {columns} columns of {cw} pixels do not fit its width {src.width}")
    count = columns * (src.height // ch)
    if args.fixed_advance:
        space_advance = args.space_advance or args.fixed_advance
    else:
        space_advance = args.space_advance or cw // 2
    glyphs = {}
    for i in range(count):
        cp = args.first + i
        x0, y0 = (i % columns) * cw, (i // columns) * ch
        box = (x0, y0, x0 + cw, y0 + ch)
        if args.bpp == 4:
            cell, cell_mask = rgba.crop(box), mask.crop(box)
            pixels = {(x, y): cell.getpixel((x, y))[:3] for y in range(ch) for x in range(cw)
                      if cell_mask.getpixel((x, y)) >= args.threshold}
            rows, dx, dy = grid_from_pixels(pixels) if pixels else ([], 0, 0)
        else:
            rows, dx, dy = trim(quantize(mask.crop(box), args.bpp, args.threshold))
        if not rows:
            if cp == 0x20:
                glyphs[cp] = dict(rows=[], x=0, y=0, advance=space_advance)
            continue
        if args.fixed_advance:
            # Monospace: the glyph keeps its place in the cell.
            x, advance = dx, args.fixed_advance
        else:
            x, advance = 0, len(rows[0]) + args.spacing
        if cp == 0x20:
            advance = space_advance
        glyphs[cp] = dict(rows=rows, x=x, y=dy, advance=advance)
    if 0x20 not in glyphs:
        glyphs[0x20] = dict(rows=[], x=0, y=0, advance=space_advance)
    return glyphs


def build(args):
    if args.grid:
        cw, ch = args.cell
        ascent = args.baseline or ch
        line_height = args.line_height or ch
        glyphs = grid_glyphs(args)
    else:
        glyphs, ascent, line_height = ttf_glyphs(args)
    for spec in args.icon:
        cp_text, path = spec.split("=", 1)
        cp = int(cp_text, 0)
        if args.bpp == 4:
            rows, xo, yo, adv = render_icon_colour(path, ascent)
        else:
            rows, xo, yo, adv = render_icon(path, args.bpp, args.threshold, ascent)
        glyphs[cp] = dict(rows=rows, x=xo, y=yo, advance=adv)
    if not glyphs:
        raise SystemExit("no glyphs")
    if len(glyphs) > 0xFFFF or max(glyphs) > 0xFFFF:
        raise SystemExit("codepoints must be in the BMP (<= 0xFFFF)")
    return write(args, glyphs, ascent, line_height)


def ttf_glyphs(args):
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
        if args.bpp == 4:
            rows, xo, yo, adv = render_ttf_glyph_colour(font, ch, args, line_height)
        else:
            rows, xo, yo, adv = render_ttf_glyph(font, ch, args.bpp, args.threshold)
        glyphs[cp] = dict(rows=rows, x=xo, y=yo, advance=adv)
    if missing:
        print("skipped (not in font): " + " ".join(f"U+{c:04X}" for c in missing), file=sys.stderr)
    return glyphs, ascent, line_height


def write(args, glyphs, ascent, line_height):
    planes = 4 // args.bpp
    height = pack(glyphs, planes)

    # One 4bpp texture holding `planes` independent atlases, each in its own bpp-wide slice of
    # the 4-bit index. A per-plane CLUT that only looks at that slice picks the plane at draw time.
    # At 4bpp there is one plane and each texel is an index into the font's own palette.
    palette, lookup = build_palette(glyphs) if args.bpp == 4 else (None, None)
    atlas = [[0] * ATLAS_WIDTH for _ in range(height)]
    for g in glyphs.values():
        shift = g["plane"] * args.bpp
        for dy, row in enumerate(g["rows"]):
            for dx, lv in enumerate(row):
                if palette:
                    lv = lookup(lv) if lv else 0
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
    # 4bpp only: the 16-entry CLUT, PS1 15-bit colours, entry 0 transparent.
    if palette:
        out += struct.pack("<16H", *palette)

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
    palette = None
    if bpp == 4:
        palette = list(struct.unpack_from("<16H", data, off))
        off += 32
    if off != len(data):
        raise SystemExit(f"trailing bytes: read {off} of {len(data)}")
    return dict(bpp=bpp, line_height=line_height, baseline=baseline, glyphs=glyphs,
                atlas=atlas, cps=cps, palette=palette)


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
                    if lv and f["palette"] and 0 <= X < width and 0 <= Y < img.height:
                        pv = f["palette"][lv]
                        px[X, Y] = ((pv & 31) << 3, ((pv >> 5) & 31) << 3, ((pv >> 10) & 31) << 3)
                    elif lv and 0 <= X < width and 0 <= Y < img.height:
                        bg = px[X, Y]
                        px[X, Y] = tuple((bg[k] * (levels - lv) + c[k] * lv) // levels for k in range(3))
            x += adv
        y += f["line_height"]
    # The atlas itself, below the sample text.
    y += 4
    for ay, row in enumerate(f["atlas"]):
        for ax, lv in enumerate(row):
            if ay + y < img.height and ax < width:
                if lv and f["palette"]:
                    v = f["palette"][lv]
                    px[ax, ay + y] = ((v & 31) << 3, ((v >> 5) & 31) << 3, ((v >> 10) & 31) << 3)
                else:
                    g = 255 * lv // 15
                    px[ax, ay + y] = (g, g, g) if lv else (50, 40, 40)
    img = img.crop((0, 0, width, min(img.height, y + len(f["atlas"]))))
    img = img.resize((img.width * scale, img.height * scale), Image.NEAREST)
    img.save(path)


def write_header(data, args):
    source = (args.grid or args.font).replace("\\", "/").rsplit("/", 1)[-1]
    size = "{}x{} cells".format(*args.cell) if args.grid else f"size {args.size}"
    lines = [
        "// Generated by tools/font_baker.py, do not edit.",
        f"// {source} at {size}, {args.bpp}bpp, {len(data)} bytes.",
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        "// 4-byte aligned so the atlas can be uploaded to VRAM straight from it",
        f"alignas(4) static constexpr uint8_t {args.header_name}[{len(data)}] = {{",
    ]
    for i in range(0, len(data), 16):
        lines.append("\t" + ", ".join(f"0x{b:02x}" for b in data[i:i + 16]) + ",")
    lines.append("};")
    with open(args.header, "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print(f"{args.header}: {args.header_name}[{len(data)}]")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("font", nargs="?", help="TTF/OTF file (not with --grid)")
    p.add_argument("size", nargs="?", type=int, help="pixel size passed to the rasteriser")
    p.add_argument("-o", "--output", required=True)
    p.add_argument("--bpp", type=int, choices=(1, 2, 4), default=1,
                   help="1 or 2: CLUT-selected planes, coloured at draw time. 4: one plane with the "
                        "font's own 16-colour palette (fill, gradient, outline, shadow, coloured icons)")
    p.add_argument("--fill", type=parse_colour, default=(255, 255, 255), metavar="RRGGBB",
                   help="4bpp: glyph fill colour (top of the gradient if --gradient is given)")
    p.add_argument("--gradient", type=parse_colour, metavar="RRGGBB", help="4bpp: fill colour at the bottom of the line")
    p.add_argument("--outline", type=int, default=0, metavar="PX", help="4bpp: outline thickness")
    p.add_argument("--outline-colour", type=parse_colour, default=(0, 0, 0), metavar="RRGGBB")
    p.add_argument("--shadow", type=parse_colour, metavar="RRGGBB", help="4bpp: drop shadow colour")
    p.add_argument("--shadow-offset", type=int, default=1, metavar="PX")
    p.add_argument("--chars", default="0x20-0x7E",
                   help="codepoints, e.g. '0x20-0x7E,0xC0-0xFF' (default printable ASCII)")
    p.add_argument("--icon", action="append", default=[], metavar="CODEPOINT=PNG")
    p.add_argument("--threshold", type=int, default=128,
                   help="1bpp and 4bpp: coverage at or above this is 'on' (default 128)")
    p.add_argument("--line-height", type=int, default=0, help="override the font's line height")
    p.add_argument("--header", help="also write the file as a C++ byte array to this path")
    p.add_argument("--header-name", default="c_fontBin", help="name of the array in --header")
    g = p.add_argument_group("PNG grid source, instead of a TTF")
    g.add_argument("--grid", metavar="PNG", help="glyphs drawn one per cell, left to right then top to bottom")
    g.add_argument("--cell", type=parse_cell, metavar="WxH", help="cell size in pixels")
    g.add_argument("--first", type=lambda v: int(v, 0), default=0x20, metavar="CODEPOINT",
                   help="codepoint of the top left cell (default 0x20)")
    g.add_argument("--columns", type=int, default=0, help="cells per row (default: as many as fit the width)")
    g.add_argument("--spacing", type=int, default=1, metavar="PX", help="added to each glyph's ink width (default 1)")
    g.add_argument("--fixed-advance", type=int, default=0, metavar="PX",
                   help="monospace: every glyph advances this far and keeps its place in the cell")
    g.add_argument("--space-advance", type=int, default=0, metavar="PX",
                   help="advance of the space (default: --fixed-advance, else half the cell width)")
    g.add_argument("--baseline", type=int, default=0, metavar="PX",
                   help="baseline from the top of the cell, where --icon glyphs sit (default: cell height)")
    p.add_argument("--preview", help="write a PNG drawn back from the output file")
    p.add_argument("--preview-text", default="The quick brown fox jumps\nover the lazy dog. 0123456789\n!?@#$%&*()[]{}<>+-=/\\\"'")
    p.add_argument("--preview-scale", type=int, default=3)
    args = p.parse_args()
    if args.grid:
        if args.font is not None:
            p.error("give either a TTF/OTF and a size or --grid, not both")
        if not args.cell:
            p.error("--grid needs --cell")
        if args.gradient or args.outline or args.shadow:
            p.error("--gradient, --outline and --shadow apply to TTF fonts; a grid keeps its own colours")
    elif args.font is None or args.size is None:
        p.error("give a TTF/OTF and a size, or --grid")
    data = build(args)
    if args.header:
        write_header(data, args)
    if args.preview:
        preview(data, args.preview, args.preview_text, args.preview_scale)


if __name__ == "__main__":
    main()
