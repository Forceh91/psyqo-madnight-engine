---
title: FONTBIN Format
sidebar_position: 6
---

# FONTBIN

A proportional bitmap font: per-glyph metrics, a sorted codepoint table, and the glyph atlas
stored at 1 or 2 bits per pixel. Produced by `tools/font_baker.py` from a TTF/OTF, plus
optional PNG icons for things like controller buttons.

Every multi-byte field is little-endian. The layout has no implicit padding except the one
alignment step noted below.

## Header

| Field | Type | Bytes | Notes |
|---|---|---|---|
| magic | char[4] | 4 | `FNTB`, no terminator. |
| version | uint8_t | 1 | `1`. |
| bpp | uint8_t | 1 | Atlas storage depth on disc: `1` or `2`. |
| glyphCount | uint16_t | 2 | Number of glyphs, and of entries in both tables below. |
| atlasWidth | uint16_t | 2 | Pixels. Always `256`, one texture page at 4bpp. |
| atlasHeight | uint16_t | 2 | Pixels, at most `256`. |
| lineHeight | uint8_t | 1 | Distance from one line's top to the next. |
| baseline | uint8_t | 1 | Distance from a line's top to its baseline. |
| reserved | uint16_t | 2 | `0`. |

16 bytes.

## Codepoint table

`uint16_t codepoints[glyphCount]`, sorted ascending. Glyph `i` in the next table is the glyph
for `codepoints[i]`, so a lookup is a binary search (or a direct index for a contiguous range
such as printable ASCII). Codepoints are Unicode, BMP only. Icons conventionally go in the
private use area from `0xE000`.

The table is followed by zero padding up to a 4-byte boundary.

## Glyph table

```cpp
struct GlyphInfo {
    uint8_t u, v;              // top-left of the glyph in the atlas
    uint8_t w, h;              // size of the glyph's rectangle; 0x0 for a space
    int8_t  xOffset, yOffset;  // where that rectangle goes, from the pen position;
                               // the pen is at the top of the line, not the baseline
    uint8_t advance;           // how far the pen moves right after this glyph
    uint8_t pad;
};
```

8 bytes each, `glyphCount` of them. Rectangles are cropped to the glyph's ink, which is why
the offsets exist. `u + w` never crosses the 256-pixel edge, so every glyph can be drawn as one
sprite out of a single texture page.

## Atlas

`atlasHeight` rows of `atlasWidth * bpp / 8` bytes. Pixels are packed least significant bits
first: at 1bpp pixel 0 is bit 0 of the byte, at 2bpp pixel 0 is bits 0-1. This is the same
order as the GPU's 4bpp textures (left pixel in the low nibble).

The GPU has no 1bpp or 2bpp texture mode, so the atlas is expanded to 4bpp as it is uploaded:
each stored value becomes one 4-bit CLUT index with the same value (0 is background, 1 is the
glyph at 1bpp, 1-3 are coverage levels at 2bpp). At 4bpp the atlas occupies `atlasWidth / 4`
VRAM halfwords per row, so `64 x atlasHeight` in VRAM. CLUT entry 0 should be transparent
(`0x0000`), and the others white (`0x7FFF`) if text colour comes from the sprite's own colour.

## Baking

```
python3 tools/font_baker.py DejaVuSans.ttf 12 -o cdrom/assets/ui.fontbin --preview ui-preview.png
```

| Option | Meaning |
|---|---|
| `size` | Pixel size given to the rasteriser. |
| `--bpp 1\|2` | Storage depth. 1 thresholds the rasterised coverage; 2 keeps 4 levels for smoother edges. |
| `--chars` | Codepoints to include, e.g. `0x20-0x7E,0xC0-0xFF`. Default is printable ASCII. Codepoints the font lacks are skipped and listed. |
| `--icon CP=PNG` | Adds a PNG as the glyph for codepoint `CP`, sitting on the baseline. Repeatable. |
| `--threshold` | 1bpp only: coverage (0-255) at or above which a pixel is on. Default 128. |
| `--line-height` | Overrides the font's own line height. |
| `--preview` | Writes a PNG drawn back from the output file, sample text plus the atlas. |

Small sizes of outline fonts threshold roughly at 1bpp. A pixel font at its native size gives
clean 1bpp output; otherwise try `--bpp 2`.
