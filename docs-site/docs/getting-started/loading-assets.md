---
title: Loading Assets
sidebar_position: 5
---

# Loading Assets

The engine loads assets by name from an archive on the disc. `tools/make_image.py` packs a directory of files into one, with nothing to install besides Python:

```bash
python3 madnight_engine/tools/make_image.py assets build/game.bin
```

Everything in the directory goes in. The name to load a file by is its path relative to the directory, such as `MODELS/HALL.MB`.

That image is for a PCDRV build, which reads it off your computer. For a bootable disc, build your game without PCDRV and give it to the script, which then writes `game.bin` and `game.cue`:

```bash
python3 madnight_engine/tools/make_image.py assets build/game.cue --exe build/madnight-engine-game.ps-exe
```

pcsx-redux's [authoring tool](https://github.com/grumpycoders/pcsx-redux/tree/main/tools/authoring) makes the same kind of disc from a list of files, and can compress them. There's an example list in the engine's `cdrom` directory, [`toc.json`](https://github.com/Forceh91/psyqo-madnight-engine/blob/main/cdrom/toc.json).

At runtime, assets are loaded through the engine's managers:

- [`ArchiveHelper`](../api/helpers.md#archivehelper) for reading files off the CD, and a [`LoadQueue`](../api/helpers.md#loadqueue) for loading a batch of them behind a [loading screen](../api/helpers.md#loading-screens)
- [`TextureManager`](../api/textures.md#loading-a-texture) for `.TIM` textures
- [`MeshManager`](../api/mesh-and-animation.md#meshmanager) for `.MESHBIN` meshes
- [`ColbinManager`](../api/physics-and-collision.md#colbinmanager) for `.COLBIN` collision meshes
- [`AnimationManager`](../api/mesh-and-animation.md#animationmanager) for `.ANIMBIN` animations
- [`FontManager`](../api/fonts.md#loading-your-own-font) for `.FONTBIN` fonts
- [`SoundManager`](../api/sound.md#soundmanager) for `.VAG` sound effects and [`ModSoundManager`](../api/sound.md#modsoundmanager) for MOD music
