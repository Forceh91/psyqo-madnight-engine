---
title: Fonts & Text
sidebar_position: 11
---

# Fonts & Text

`src/font/` draws text. A `FontBin` is a loaded font, `FontManager` loads them, and `FontRenderer` prints with one.

For text on a HUD or in a menu, use a [`TextHUDElement`](./ui.md#texthudelement) or a [`MenuItem`](./ui.md#menuitem). They print for you. Use a `FontRenderer` when you want alignment, word wrap, text in the 3D world, or text in a loading scene.

![Text drawn with the system font and a baked font: left, right and centre aligned, word wrapped, and placed in the world](./img/fonts.png)

## Printing text

`src/font/font_renderer.hh`

Make a `FontRenderer` with a font and print with it. It is small and holds no memory, so you can make one each frame.

```cpp
FontRenderer text(Renderer::Instance().SystemFont());
text.Print("PAUSED", {10, 10}, COLOUR_WHITE);
text.Printf({10, 24}, COLOUR_YELLOW, "Score: %d", score);
```

The position is the top left of the first line. `\n` starts a new line.

`SystemFont()` is built into the engine and always loaded: DejaVu Sans at 12 pixels, with the printable ASCII characters. It uses the 64x48 block of VRAM at `{960, 256}`, so keep your textures out of there.

Things to know:

- **Call `Renderer::Process()` first in the frame, and print after `Render()`.** Text printed before `Render()` is drawn under the 3D scene. In a scene that only calls `Clear()`, like a loading scene, print after that.
- **The colour is the colour you see**: `0xFF` is full brightness and `0x80` is half. A 4bpp font has its own colours and ignores it.
- **`Printf` cuts text longer than 127 characters.** `Print` has no limit.
- **Each letter costs 20 bytes** of the renderer's per-frame memory, and each `Print` another 8. The [`PerfMonitor`](./core.md#perfmonitor) shows how much a frame uses.
- A character the font does not have is skipped.

You can also give the `FontRenderer` a colour once and leave it out of each call. It is a light grey if you never set one.

```cpp
FontRenderer text(Renderer::Instance().SystemFont(), COLOUR_YELLOW);
text.Print("Ready?", {10, 10});
```

### Alignment

With `CENTRE` or `RIGHT`, the x position is the middle or the right edge of the text instead of the left edge. Each line is aligned on its own.

```cpp
FontRenderer title(font, TextAlignment::CENTRE);
title.Print("Game Over", {160, 40}, COLOUR_WHITE); // 160 is the middle of the screen

FontRenderer score(font, TextAlignment::RIGHT);
score.Print("99999", {310, 10}, COLOUR_WHITE); // ends at x = 310
```

`SetTextAlignment` changes it later.

### Word wrap

Turn on `SetAutoWrap` and long lines break between words. `SetMaxWidth` is how wide a line can be, in pixels. It starts at the width of the screen, so set it if your text does not start at the left edge.

```cpp
FontRenderer dialogue(font);
dialogue.SetAutoWrap(true);
dialogue.SetMaxWidth(200);
dialogue.Print("The shop closes at nine. Come back tomorrow, and bring the key.", {20, 150}, COLOUR_WHITE);
```

A single word wider than the maximum is not broken up.

### Text in the world

`PrintWorld` puts text at a point in the 3D scene, for a name over a character or a label on a door. Things in front of it cover it.

```cpp
FontRenderer sign(font, TextAlignment::CENTRE);
sign.PrintWorld("Exit", doorPos, COLOUR_YELLOW);
renderer.Render(deltaTime); // after PrintWorld, the other way round from Print
```

It always faces the camera, and stays the same size however far away it is unless you turn on [distance scaling](#scaling-with-distance). It needs an active camera, and draws nothing without one. The point is the top left of the text, so centre it for a label.

`Print` can do the same for text at a screen position: give it a z index other than 0 as the last argument, and call it before `Render()`.

### Scaling with distance

`ScaleWithDistance` makes `PrintWorld` text shrink as it gets further from the camera:

```cpp
FontRenderer sign(font, TextAlignment::CENTRE);
sign.ScaleWithDistance(12); // never smaller than 12 pixels per line
sign.PrintWorld("Exit", doorPos, COLOUR_YELLOW);
```

The text is full size up to `3.0_ws` from the camera (3 Blender units, 6 metres), half size at `6.0_ws`, and so on. It never gets bigger than full size.

The number is the smallest line height you want, in pixels. The text stops shrinking when it gets there, so it stays readable far away. It is 1 if you leave it out. The system font is 15 pixels per line at full size, and hard to read below about 12.

- `DisableScaleWithDistance` turns it off again. `Print` and `Printf` never scale.
- The text hangs down from its position. For a name over a character, put the position high enough that full size text clears their head.
- `SetMaxWidth` does not shrink with the text, so wrapped text can break in different places as the distance changes.
- Each letter costs 40 bytes of the renderer's per-frame memory instead of 20.
- If you baked your font with an engine older than v2.1.0, bake it again. One of its letters can draw wrong when it scales.

## Loading your own font

A font is a `.fontbin` file, baked from a TTF, an OTF or a PNG of hand-drawn letters. The [FONTBIN guide](../guides/fontbin.md#baking) has every option.

```bash
python3 madnight_engine/tools/font_baker.py MyFont.ttf 14 -o cdrom/assets/menu.fontbin --preview menu-preview.png
```

Look at the preview before you go further. Small sizes of some fonts come out rough, and a font made for low resolutions looks best.

Then load it like any other asset, with a line in your [scene manifest](../guides/scenebin.md#font-placement):

```
font UI/MENU.FNT 320 0 0 240
```

or a [`LoadQueue`](./helpers.md#loadqueue) entry:

```cpp
eastl::vector<LoadQueue> files = {
    {.name = "UI/MENU.FNT", .type = LoadFileType::FONT, .x = 320, .y = 0, .clutX = 0, .clutY = 240},
};
co_await g_madnightEngine.HardLoadingScreen(eastl::move(files), &gameplayScene);
```

Once it has loaded, ask for it by the same name:

```cpp
FontBin *menuFont = nullptr;
g_madnightEngine.m_fontManager.GetFontFromName("UI/MENU.FNT", &menuFont); // nullptr if it is not loaded

m_menu.SetDefaultFont(menuFont);
```

### Where it goes in VRAM

`x`, `y` is where the letters go and `clutX`, `clutY` where the palette goes. As with [textures](./textures.md#placing-textures-in-vram), you choose, and nothing checks for overlaps.

- `x` must be a multiple of 64 and `clutX` a multiple of 16.
- The letters are 64 wide in VRAM. The baker prints how tall they are, and they must fit in one texture page, so they cannot cross `y = 256` or go past the bottom of VRAM. If you scale the font with distance, leave at least one row free below it in the page too, or its bottom row of letters can draw wrong.
- The palette is 16 wide and takes 4 rows for a 1bpp font, 2 for a 2bpp font and 1 for a 4bpp font.

If the position is not allowed, the font does not load and a message starting with `FONT:` is printed.

### Fonts stay loaded

A hard load does not clear fonts, so one you load at start-up works in every level. Keep its VRAM free in every level too: a texture loaded over it ruins the letters, and loading the font again by name does nothing while it is still loaded. Unload it first:

```cpp
g_madnightEngine.m_fontManager.UnloadFont("UI/MENU.FNT");
```

Nothing checks whether a menu or HUD still uses the font, so give those another font before you unload it. Up to 10 fonts can be loaded at once, not counting the system font.

### A font without a file

`font_baker.py --header` also writes the font as a C++ array, for a font that has to work before the disc is read. Load it with `ParseFont`, once, in your scene's `start()`:

```cpp
#include "ui_font.inc" // from --header ui_font.inc --header-name c_uiFontBin

// a member of your scene. you own it, FontManager does not know about it
FontBin m_uiFont;

bool ok = FontManager::ParseFont(c_uiFontBin, sizeof(c_uiFontBin), 320, 0, 0, 240, &m_uiFont);
```

## Accents and button icons

`Print` reads one byte per character, so it can only reach characters `0x00` to `0xFF`. It does not read UTF-8.

**Accents:** bake them in with `--chars 0x20-0x7E,0xA0-0xFF`, and write them as `\xNN`, using the character's Unicode number. A letter typed straight into the source is usually saved as UTF-8 and comes out as two wrong characters.

```cpp
text.Print("Caf\xE9", {20, 200}, COLOUR_WHITE); // Café
```

**Button icons:** `--icon` adds a PNG as a character. Give it a number from `0x80` to `0x9F`, which no letter uses:

```bash
python3 madnight_engine/tools/font_baker.py MyFont.ttf 14 -o cdrom/assets/menu.fontbin --icon 0x80=cross.png
```

```cpp
text.Print("\x80 Confirm", {20, 60}, COLOUR_WHITE);
```

If the next character is a digit or a letter from A to F, C++ reads it as part of the number. Split the string there: `"\x80" "Back"`.
