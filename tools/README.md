# Using the tools

## The Blender add-on

Everything that comes out of Blender can be exported from one place, the Madnight tab in the sidebar of the 3D view (press N). It is made from the scripts below, which all still work by themselves.

Get `madnight_blender.zip` from the [latest release](https://github.com/Forceh91/psyqo-madnight-engine/releases/latest), or make it yourself:

```
python3 madnight_engine/tools/make_blender_addon.py
```

Then install it with Edit > Preferences > Add-ons > Install from Disk. Turn off the add-ons you made from the separate scripts first. It needs Blender 4.2 or later.

The steps in the tab go from top to bottom, and each has a tick when there is nothing left to do for it. Export Level at the end writes the meshes, the collision, the animations and the level to your assets folder, and a scene file that loads them all. Set `toc.json` in the first step to also have new files added to it.

## Meshbins

For creating Meshbins you need to export out of Blender using the [./blender_obj_skeleton_exporter.py] script, and then you can use [./obj-to-meshbin.py] to convert that into an actual meshbin file format.

You need to provide the input obj file, the output destination file, and the texture size

```
python3 madnight_engine/tools/obj-to-meshbin.py ../assets/Lake\ Dock/map.obj cdrom/assets/map.meshbin 128
```

Give it a directory instead and it converts every `.obj` in it to `<name>.meshbin` in the output directory:

```
python3 madnight_engine/tools/obj-to-meshbin.py ../assets/level_split/ cdrom/assets/level/ 128
```

Add `--name model` to number the outputs `model_0.mb`, `model_1.mb` and so on, in sorted `.obj` order, or give a pattern with `{n}` such as `--name "HALL{n:02}.MB"` for `HALL00.MB`, `HALL01.MB`. It prints which `.obj` became which file.

### Splitting level meshes

The engine lights each object once, from the middle of its bounding sphere, so one big level mesh is lit the same all over. [./blender_split_mesh.py] splits meshes into square chunks on the ground plane, and each chunk into its floor, its ceiling and its walls, so each piece is lit from its own side. It also keeps every piece under the mesh manager's face limit, so it doubles as level chunking.

Install it as an add-on, select the meshes to split, or select nothing to split the whole scene, then run Object > Split Meshes for Madnight. A chunk size of 0 picks one from the size of the meshes. The pieces go into a `<object>_split` collection and the original is hidden; running it again replaces them. It prints how many mesh slots the pieces leave free, and warns when that drops under 10.

A game object takes one texture, so faces with different materials always go in different pieces. For the fewest pieces give each material one texture, and keep each area of the level on as few materials as you can, ideally one atlas per area.

To export the pieces, select the `<object>_split` collections in the outliner (or the pieces you want) and turn on One File per Object in the OBJ+SKEL exporter: each mesh is written to its own `<object name>.obj` next to the file you pick. It also runs headless:

```
blender -b level.blend --python madnight_engine/tools/blender_split_mesh.py -- --cell 4 --save level_split.blend
```

### Exporting a level

File > Export > Madnight level, in the same add-on as the OBJ+SKEL exporter, writes each mesh once plus a list of where every object stands. [./levelbin_converter.py] turns that into a LEVELBIN and its meshbins:

```
python3 madnight_engine/tools/levelbin_converter.py store.json LEVELS/STORE.LVL --asset-root assets/
```

How to set the scene up, and the format, are in [docs-site/docs/guides/levelbin.md](../docs-site/docs/guides/levelbin.md).

## Textures

Create a texture in GIMP and export as jpg/png (256x256 max), make sure its a square. After exporting use a tool like Imagemagick to conmvert it into something the PSX will understand.

You need to provide the input png file, the output png file, the depth, and the number of colours

```
convert ../assets/Lake\ Dock/atlas.png -depth 8 -colors 256 ../assets/Lake\ Dock/atlas_tim.png
```

Once its been converted you can then create a TIM file using [./tim_creator.py]. You should specify the input png file, the output TIM file, and number of colours (256 max)

```
python3 ./madnight_engine/tools/tim_creator.py -o cdrom/assets/map.tim --quantize 256 "../assets/Lake Dock/atlas_tim.png"
```

### Alternative to Python

If you don't have Python and/or ImageMagick installed then there is an alternative that you can use which is the **web version** of [TIM Tool](https://tools.psx.dev/timweb/). It allows you to import images, lay them out where you desire, and then export them all as .TIM files.

When using this version you can apply complete transparency to your image and it will automatically apply the right settings to the image to make it transparent in your game. Anything that is pure black will be replaced to a dark grey (0x0421), or colour of your choosing.

## Asset images

The engine loads its files from an archive on the disc. [./make_image.py] packs a directory into one, with nothing to install besides Python. There is no list of files to keep: everything in the directory goes in, named by its path relative to it, such as `MODELS/HALL.MB`.

For a PCDRV build, which reads the image off your computer:

```
python3 madnight_engine/tools/make_image.py assets build/game.bin
```

Give it your game with `--exe` and it makes a bootable disc instead, `game.bin` and `game.cue`. Build the game without PCDRV for this one:

```
python3 madnight_engine/tools/make_image.py assets build/game.cue --exe build/madnight-engine-game.ps-exe
```

# Fonts

Use [./font_baker.py] to turn a TTF/OTF into a FONTBIN file: per-glyph metrics plus a 4bpp atlas holding 4 planes of 1bpp glyphs (or 2 of 2bpp), each plane picked by its own CLUT, or with `--bpp 4` one plane of coloured glyphs (fill, gradient, outline, shadow) with the font's own palette. PNG icons such as controller buttons can be added as extra glyphs. A hand-drawn bitmap font can come from a PNG grid instead of a TTF, one glyph per cell. The format is in [docs-site/docs/guides/fontbin.md](../docs-site/docs/guides/fontbin.md).

```
python3 ./madnight_engine/tools/font_baker.py DejaVuSans.ttf 12 -o cdrom/assets/ui.fontbin --icon 0x80=cross.png --preview ui-preview.png
python3 ./madnight_engine/tools/font_baker.py --grid keys.png --cell 6x8 --first 0x20 -o cdrom/assets/keys.fontbin --preview keys-preview.png
```

`--header PATH` also writes the font as a C++ byte array (named by `--header-name`), for a font compiled into the executable instead of loaded from the disc. That is how the engine's system font, `src/font/system_font.inc` (DejaVu Sans, licence in `src/font/LICENSE-DejaVu.txt`), is made:

```
python3 tools/font_baker.py DejaVuSans.ttf 12 -o system.fontbin --header src/font/system_font.inc --header-name c_systemFontBin
```

# Animations

Load an unskinned animation into Blender, and use the [./blender_animbin.py] script to export it to a very basic version of an ANIMBIN file. The script needs updating to allow for things like marker creation etc.

# World scale

The engine's convention is that 1 Blender unit is 2 m. So `1.0_ws` is 2 m, `0.5_ws` is 1 m, and `ONE_METRE` (`src/core/world_defs.hh`) is defined as `0.5_ws`.

Blender will show a 25 unit wall as 25 m, while the engine treats it as 50 m. To make Blender's displayed metres match, set the scene's Unit Scale to 2.0, or model at half size.
