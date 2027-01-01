---
title: SCENEBIN Format
sidebar_position: 5
---

# SCENEBIN

A manifest of files to load. Produced by `tools/scenebin_converter.py` from a plain text
source file, consumed by `SceneLoader::LoadScene`.

A SCENEBIN does not contain assets. It expands into entries on `FileLoader`'s work queue,
each of which is then loaded by the manager for its type. Loading one is how you avoid
hand-writing a long `eastl::vector<LoadQueue>` in game code.

Every multi-byte field is little-endian.

## Binary layout

| Field | Type | Bytes | Notes |
|---|---|---|---|
| magic | char[8] | 8 | `SCENEBIN`, no terminator. |
| marker | uint8_t | 1 | `0`. Version 1 files have a `uint8_t` fileCount here instead, see below. |
| version | uint8_t | 1 | `2`. |
| fileCount | uint16_t | 2 | 0-65535. |

Then `fileCount` entries, each:

| Field | Type | Bytes | Notes |
|---|---|---|---|
| type | uint8_t | 1 | A `LoadFileType` value, see below. |
| nameLen | uint8_t | 1 | Length of `name` in bytes. |
| name | char[nameLen] | nameLen | Archive-relative path. **Not** null-terminated on the wire. |
| vramX | uint16_t | 2 | TEXTURE, TEXTURE_EXTRA and FONT entries only. For textures, `0xFFFF` means take it from the TIM. |
| vramY | uint16_t | 2 | TEXTURE, TEXTURE_EXTRA and FONT entries only. For textures, `0xFFFF` means take it from the TIM. |
| clutX | uint16_t | 2 | TEXTURE, TEXTURE_EXTRA and FONT entries only. For textures, `0xFFFF` means take it from the TIM. |
| clutY | uint16_t | 2 | TEXTURE, TEXTURE_EXTRA and FONT entries only. For textures, `0xFFFF` means take it from the TIM. |
| flags | uint32_t | 4 | TEXTURE_EXTRA entries only. Passed to `LoadTIM` as `userFlags`, see below. |

### Texture placement

The four placement values are present only when `type` is TEXTURE, TEXTURE_EXTRA or FONT. Every
other type ends its entry after the name. Font placement is described [below](#font-placement).

`vramX`/`vramY` are where the image goes in VRAM, `clutX`/`clutY` where its palette goes.
They are passed straight through to `TextureManager::LoadTIM`, which does no automatic
packing, so placement has to be planned per texture. Putting it in the manifest is what
keeps a scene's VRAM layout in one place instead of scattered through game code.

All four are used exactly as given, and 0 is a real coordinate. Write `auto` in place of a
number to mean "use the position stored in the TIM file itself" for that coordinate; the
converter encodes it as `0xFFFF`, which VRAM can never hold. See the
[textures page](../api/textures.md).

### Texture Extra placement

A TEXTURE_EXTRA entry carries the same four placement values as TEXTURE, followed by
`flags`. The converter accepts 0 or 1.

Set `flags` to 1 for a texture with holes (transparent texels you can see through), so advanced
fog is drawn on the texels and not on the holes. Textures used by an object with
`RF_QUICK_ADVANCED_FOG` need it too, holes or not; see [quick advanced fog](../api/render.md#quick-advanced-fog)
for why.

### Font placement

For a FONT entry, `vramX`/`vramY` are where the glyph atlas goes and `clutX`/`clutY` where its
first CLUT goes; there is no TIM to take them from, so `0xFFFF` is not allowed. `vramX` must be a
multiple of 64 (the atlas is a full texture page wide) and the atlas must not cross the bottom of
its page (`vramY % 256` plus the atlas height at most 256). `clutX` must be a multiple of 16. A
1bpp font uses 4 CLUT rows from `clutY` down, a 2bpp font 2, and a 4bpp font 1. See the
[FONTBIN format](fontbin.md) for the rest.

## Types

`LoadFileType` is defined in `src/helpers/load_queue.hh`.

| Value | Name | Manifest keyword | Extension | Loaded by |
|---|---|---|---|---|
| 0 | OBJECT | `object` | `.meshbin` | `MeshManager::LoadMesh` |
| 1 | TEXTURE | `texture` | `.TIM` | `TextureManager::LoadTIM` |
| 2 | MOD_FILE | `mod_file` | `.MOD` | `ModSoundManager::LoadMODSound` |
| 3 | ANIMATION | `animation` | `.animbin` | `AnimationManager::LoadAnimation` |
| 4 | COLBIN | `colbin` | `.colbin` | `ColbinManager::LoadColbin` |
| 5 | VAG | `vag` | `.VAG` | `SoundManager::LoadVAGFile` |
| 6 | TEXTURE_EXTRA | `texture_extra` | `.TIM` | `TextureManager::LoadTIM` |
| 7 | FONT | `font` | `.fontbin` | `FontManager::LoadFont` |
| 8 | LEVEL | `level` | `.LVL` | Its objects are created once everything else is loaded, see [LEVELBIN](levelbin.md) |
| 9 | ANIMATION_KEEP | `animation_keep` | `.animbin` | `AnimationManager::LoadAnimation`, and it [stays loaded](../api/mesh-and-animation.md#keeping-a-file-loaded) |
| 255 | SCENE | not emitted, see below | `.scenebin` | `SceneLoader::LoadScene`, recursively |

"Loaded by" names the method that ultimately handles each type; as of v0.0.1 these are instance methods on `MadnightEngine`'s manager members (e.g. `g_madnightEngine.m_meshManager.LoadMesh`), not static calls — see [Updating the Engine → v0.0.1](../getting-started/updating-the-engine.md#v001-instance-based-managers).

## Source manifest

Plain text, one entry per line, whitespace separated. Blank lines are ignored and lines
beginning with `#` are comments. `texture` and `font` lines take exactly four placements: `vramX vramY
clutX clutY`. Each is an integer, or, for a texture, `auto` to take that coordinate from the TIM file.
`texture_extra` lines take the same four followed by `flags`.

```
# scene manifest
vag SFX/FCNTNA.VAG
texture TEXTURES/LOGO.TIM 320 0 0 240
texture_extra TEXTURES/SMS.TIM 320 0 0 240 1
texture UI/CS_UI.TIM 320 129 0 241
font UI/MENU.FNT 384 0 0 242
object MODELS/SBSKT.MB
object MODELS/SCART.MB
```

```
python3 tools/scenebin_converter.py scene.txt scene.scenebin --asset-root assets/
```

That example converts to 7 entries and 162 bytes.

The [Blender add-on](overview.md#from-blender) writes one of these for each level you export. It makes the file again every time, so put your sounds, fonts and HUD textures in one of your own. `LoadFiles` takes both at once.

`level` lines can go anywhere. The converter moves them to the end, after the meshes and textures
their objects use. Everything else keeps its order.

## Nested scenes

`SCENE` is 255, which fits a `uint8_t` fine, and both `SceneLoader::LoadScene` and
`FileLoader::LoadFiles` handle it: a SCENE entry parses with the same layout as any
non-texture entry, and `FileLoader` recursively expands it into the same queue while
iterating, growing the total file count in place. Nested scene loading works today.

The converter does not currently emit SCENE entries. That is a limitation of the tool, not
of the format or the engine.

## Loading a scene

```cpp
eastl::vector<LoadQueue> files = {{.name = "LEVEL01.SCENEBIN", .type = LoadFileType::SCENE}};
co_await g_madnightEngine.m_fileLoader.LoadFiles(eastl::move(files));
```

`SceneLoader` (`src/scenes/scene_loader.hh`) is what actually parses the `.scenebin` manifest into queue entries, but as of v0.0.1 it's a private member of `FileLoader`, not reachable from game code directly — pass a `SCENE`-type entry into `FileLoader::LoadFiles` (or `HardLoadingScreen`/`SoftLoadingScreen`, see below) instead, and it'll be expanded internally.

`LoadFiles` clears every asset pool first unless you pass `false` as its second argument.
`MadnightEngine::HardLoadingScreen` and `SoftLoadingScreen` wrap this pair with a loading
scene; hard clears the pools, soft does not.

## Caveats

- **Names are not null-terminated on the wire.** The reader constructs a string from exactly
  `nameLen` bytes. A tool writing a terminator will produce paths with a trailing NUL in
  them.
- **`nameLen` is bounds-checked** against `MAX_ARCHIVE_FILE_NAME_LEN` (255) by the reader.
- **Version 1 files still load.** Version 1 has no marker or version byte: the byte after the
  magic is a `uint8_t` `fileCount`, so it holds at most 255 entries. The reader tells the two
  apart by that byte: a `0` followed by more data is version 2, because a version 1 file with
  0 entries ends there. The converter only writes version 2.
