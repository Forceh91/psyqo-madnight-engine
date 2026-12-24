---
title: FONTBIN Format
sidebar_position: 6
---

# FONTBIN

A proportional bitmap font: per-glyph metrics, a sorted codepoint table, and a 4bpp atlas
that holds either 4 planes of 1bpp glyphs (or 2 planes of 2bpp glyphs) on top of each other,
or one plane of full 4bpp glyphs with the font's own 16-colour palette.
Produced by `tools/font_baker.py` from a TTF/OTF or a hand-drawn PNG glyph grid, plus optional
PNG icons for things like controller buttons.

This page covers the baking options and the file format. To load a font and print with it, see
[Fonts & Text](../api/fonts).

Every multi-byte field is little-endian. The layout has no implicit padding except the one
alignment step noted below.

## Header

| Field | Type | Bytes | Notes |
|---|---|---|---|
| magic | char[4] | 4 | `FNTB`, no terminator. |
| version | uint8_t | 1 | `1`. |
| bpp | uint8_t | 1 | Bits per glyph pixel: `1` (4 planes), `2` (2 planes) or `4` (1 plane, own palette). |
| glyphCount | uint16_t | 2 | Number of glyphs, and of entries in both tables below. |
| atlasWidth | uint16_t | 2 | Pixels. Always `256`, one texture page at 4bpp. |
| atlasHeight | uint16_t | 2 | Pixels, at most `256`. Every plane has this size. |
| lineHeight | uint8_t | 1 | Distance from one line's top to the next. |
| baseline | uint8_t | 1 | Distance from a line's top to its baseline. |
| reserved | uint16_t | 2 | `0`. |

16 bytes.

## Codepoint table

`uint16_t codepoints[glyphCount]`, sorted ascending. Glyph `i` in the next table is the glyph
for `codepoints[i]`, so a lookup is a binary search (or a direct index for a contiguous range
such as printable ASCII). Codepoints are Unicode, BMP only. The
engine's `FontRenderer` reads one byte per character, so it can only print codepoints up to
`0xFF`. Put icons at `0x80` to `0x9F`, which no letter uses.

The table is followed by zero padding up to a 4-byte boundary.

## Glyph table

```cpp
struct GlyphInfo {
    uint8_t u, v;              // top-left of the glyph in the atlas
    uint8_t w, h;              // size of the glyph's rectangle; 0x0 for a space
    int8_t  xOffset, yOffset;  // where that rectangle goes, from the pen position;
                               // the pen is at the top of the line, not the baseline
    uint8_t advance;           // how far the pen moves right after this glyph
    uint8_t plane;             // which plane of the atlas holds this glyph
};
```

8 bytes each, `glyphCount` of them. Rectangles are cropped to the glyph's ink, which is why
the offsets exist. `u + w` never crosses the 256-pixel edge, so every glyph can be drawn as one
sprite out of a single texture page. `u` is always even: from an odd `u`, the console
repeats a pixel wherever the sprite crosses a multiple of 16 in the texture.

`u, v` are relative to the atlas, wherever it is in VRAM. `FontManager` works out the offset within
the texture page when it loads the font, and `FontRenderer` adds it when it draws. The atlas has to
fit in one texture page (`y % 256 + atlasHeight <= 256`), or the font does not load.

## Atlas

A plain 4bpp texture: `atlasHeight` rows of `atlasWidth / 2` bytes, left pixel in the low
nibble, ready to upload as is. It occupies `atlasWidth / 4` = 64 VRAM halfwords per row.

The 4-bit index is split into planes, each a separate atlas of `bpp`-bit glyphs: at 1bpp,
plane `p` is bit `p` of the index; at 2bpp, plane 0 is bits 0-1 and plane 1 is bits 2-3.
Glyphs in different planes share texels, so the atlas is a quarter (or half) the size of one
holding the same glyphs at 4bpp.

A plane is selected by its CLUT. `FontManager` makes and uploads one 16-entry CLUT per plane, where entry `i` looks only
at that plane's bits of `i`: at 1bpp, entry `i` of plane `p`'s CLUT is the text colour if bit `p`
of `i` is set and `0x0000` (transparent) if not. At 2bpp the plane's 2-bit value picks
transparent or one of three shades. A glyph is drawn with the CLUT of its `plane`; everything
else about the sprite is the same. With grey CLUT colours, the sprite's own colour tints the text.
The engine uses grey 16 (`0x4210`) as its brightest shade, half of white, because the GPU
multiplies each texel by the sprite colour / 128: the colour a 1bpp or 2bpp font is printed with
is then the colour on screen, `0xFF` full brightness and `0x80` half.

### 4bpp: one plane, own palette

At `bpp` 4 every glyph has `plane` 0 and each texel is a plain palette index. The palette comes
after the atlas: `uint16_t clut[16]`, PS1 15-bit colours, entry 0 transparent (`0x0000`). An
opaque black is stored as `0x8000`, because `0x0000` would be transparent. `FontManager`
uploads it as the font's single CLUT, straight from the file buffer (it starts on a 4-byte
boundary). `FontRenderer` draws the sprites with colour `0x80, 0x80, 0x80`, so the palette comes
out unchanged.

## Baking

```
python3 tools/font_baker.py DejaVuSans.ttf 12 -o cdrom/assets/ui.fontbin --preview ui-preview.png
```

| Option | Meaning |
|---|---|
| `size` | Pixel size given to the rasteriser. |
| `--bpp 1\|2\|4` | Bits per glyph pixel. 1 thresholds the rasterised coverage (4 planes); 2 keeps 4 levels for smoother edges (2 planes); 4 bakes colours into the font's own palette (1 plane). |
| `--fill RRGGBB` | 4bpp: glyph colour, the top of the gradient if `--gradient` is given. Default white. |
| `--gradient RRGGBB` | 4bpp: fill colour at the bottom of the line, blended top to bottom. |
| `--outline PX`, `--outline-colour RRGGBB` | 4bpp: outline thickness and colour. The outline widens each glyph's advance by `PX`. |
| `--shadow RRGGBB`, `--shadow-offset PX` | 4bpp: drop shadow down and right. |
| `--chars` | Codepoints to include, e.g. `0x20-0x7E,0xC0-0xFF`. Default is printable ASCII. Codepoints the font lacks are skipped and listed. |
| `--icon CP=PNG` | Adds a PNG as the glyph for codepoint `CP`, sitting on the baseline. Use `0x80` to `0x9F`. Repeatable. At 4bpp it keeps its own colours. |
| `--threshold` | 1bpp and 4bpp: coverage (0-255) at or above which a pixel is on. Default 128. |
| `--line-height` | Overrides the font's own line height. |
| `--preview` | Writes a PNG drawn back from the output file, sample text plus the atlas. |

Small sizes of outline fonts threshold roughly at 1bpp. A pixel font at its native size gives
clean 1bpp output; otherwise try `--bpp 2`. The native size is the font's em in pixels
(`unitsPerEm` divided by the units per pixel), which is not always the cell height: an 8x14 font
drawn on a 16-pixel em needs `16`, and a wrong size silently drops or doubles rows. Check the
preview.

At 4bpp, every colour used by the glyphs and icons shares the 15 palette slots. If there are
more, the tool quantises them down and says so; check the preview.

### From a PNG grid

A hand-drawn bitmap font is a PNG with one glyph per cell, left to right then top to bottom,
the top left cell being `--first`. Give `--grid` and `--cell` instead of a font and a size:

```
python3 tools/font_baker.py --grid keys.png --cell 6x8 --first 0x20 -o cdrom/assets/keys.fontbin --preview keys-preview.png
```

A pixel is on where its alpha is at or above `--threshold`, or its luminance when the PNG has no
alpha. At `--bpp 2` partial alpha keeps its level, and at `--bpp 4` the glyphs keep the PNG's own
colours. Each glyph is cropped to its ink and keeps its row in the cell as `yOffset`. Empty cells
are skipped, except the space, which is always in the font.

| Option | Meaning |
|---|---|
| `--grid PNG` | The glyph sheet. |
| `--cell WxH` | Cell size in pixels. `lineHeight` is `H` unless `--line-height` is given. |
| `--first CP` | Codepoint of the top left cell. Default `0x20`. |
| `--columns N` | Cells per row. Default: as many as fit the PNG's width. |
| `--spacing PX` | Proportional: a glyph advances its ink width plus this. Default 1. |
| `--fixed-advance PX` | Monospace: every glyph advances `PX` and keeps its column in the cell. |
| `--space-advance PX` | The space's advance. Default `--fixed-advance`, else half the cell width. |
| `--baseline PX` | `baseline` in the header, where `--icon` glyphs sit. Default the cell height. |

`--chars`, `--gradient`, `--outline` and `--shadow` do not apply to a grid.
