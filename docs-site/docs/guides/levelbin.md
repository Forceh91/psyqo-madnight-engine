---
title: LEVELBIN Format
sidebar_position: 6
---

# LEVELBIN

A list of what is in a level and where: one entry per object, with its mesh, texture, position,
rotation, tag and collision box, and one per point light. Made from a Blender scene by the level
exporter and `tools/levelbin_converter.py`.

A LEVELBIN does not contain meshes or textures. It names them, and they have to be loaded before
the objects are created. Listing both in a [SCENEBIN](scenebin.md) does that.

## From Blender

The Madnight tab of the [Blender add-on](overview.md#from-blender) makes a level and everything in it with one button. This is how to do it with the scripts, and what goes in it is the same for both.

Install [`blender_obj_skeleton_exporter.py`](https://github.com/Forceh91/psyqo-madnight-engine/blob/main/tools/blender_obj_skeleton_exporter.py)
as an add-on. It adds File > Export > Madnight level, a Madnight panel in the Object properties of
meshes, empties and point lights, and another in the Material properties for the texture.

Place objects as you would in any scene. Each mesh and each empty becomes a game object:

| In the engine | Comes from |
|---|---|
| Name | The object's name, up to 31 characters. |
| Position and rotation | The object's origin and rotation. |
| Mesh | The object's mesh. Objects that share a mesh (Alt+D) share one meshbin. |
| Texture | Texture Name in the material's Madnight panel: `HALL` becomes `TEXTURES/HALL.TIM`. If it's empty, the name of the image in the material's first Image Texture node: `atlas.png` becomes `TEXTURES/ATLAS.TIM`. |
| Tag, box, render flags, LODs | The Madnight panel. |

- **Scale goes in the mesh.** A game object has no scale, so a mesh used at two sizes becomes two
  meshbins.
- **One texture per object.** A mesh with more materials only gets its first texture, and the
  exporter warns about it. `blender_split_mesh.py` splits a mesh by material.
- **LODs** are other objects in the scene. An object picked as a LOD is not placed in the level
  itself. It is exported at the size of the object it stands in for.
- **Empties** are for things without a mesh, such as triggers and spawn points. Set Box to Trigger
  and leave Box Size at 0 to use the size of the empty; the Cube display type shows the real box.
- **Point lights** become [point lights](../api/render.md#point-lights), with their name, position and
  colour. Radius and Advanced are in the Madnight panel. Other kinds of light are left out, with a
  warning. The Power of a light isn't used. A level can have 8 of them.
- **Not exported:** hidden objects, objects with the panel's checkbox off, collision shapes for
  `blender_colbin.py` (anything in a collection named `COL`, or with a name that starts with `col_`), and collection instances (use Object > Apply > Make Instances Real).

Export to `store.json`. The meshes go next to it in `store_meshes/`. Then convert it all:

```bash
python3 madnight_engine/tools/levelbin_converter.py store.json LEVELS/STORE.LVL --asset-root assets/
```

That writes the level and every mesh into `assets/`, and prints the lines to put in the scenebin.
Texture placement stays in the scenebin, so exporting the level again does not touch it. A mesh
keeps its name from one export to the next.

Add `--no-meshes` to only write the level, for when objects moved but no mesh changed.

Make the TIMs before converting. Textures can all be different sizes: each mesh gets its UVs for the
size of its own TIM, read from the asset root, so the image in Blender can also be bigger than the
TIM. Until a TIM is there the size of the image in Blender is used, with a warning.

## Binary layout

Every multi-byte field is little-endian. A string is a `uint8_t` length followed by that many
characters, with no terminator. Because of them, the numbers in an entry are not aligned.

| Field | Type | Bytes | Notes |
|---|---|---|---|
| magic | char[8] | 8 | `LEVELBIN`, no terminator. |
| version | uint8_t | 1 | `1`. |
| unused | uint8_t | 1 | `0`. |
| count | uint16_t | 2 | Number of entries, of every type. |

Then `count` entries, each starting with:

| Field | Type | Bytes | Notes |
|---|---|---|---|
| type | uint8_t | 1 | See below. |
| unused | uint8_t | 1 | `0`. |
| size | uint16_t | 2 | Bytes in this entry after this field. |

Always go to the next entry with `size`. It is what lets a loader skip a type it does not know, or
fields added to the end of one it does.

| Type | Entry |
|---|---|
| 0 | Game object |
| 1 | Point light |
| 2 | Reserved for particle emitters |

### Game object

| Field | Type | Bytes | Notes |
|---|---|---|---|
| position | int32_t[3] | 12 | Raw values of a `psyqo::Vec3`. |
| rotation | int16_t[3] | 6 | Raw values of a `GameObjectRotation`, from `-1.0_pi` up to `1.0_pi`. |
| renderFlags | uint16_t | 2 | Bit n is set when `RenderFlags` n is. |
| tag | uint8_t | 1 | A `GameObjectTag`. |
| boxType | uint8_t | 1 | `0` none, `1` for `SetAsTrigger`, `2` for `SetCollisionBox`. |
| boxSize | int32_t[3] | 12 | Full size, raw. All 0 when `boxType` is 0. |
| lodCount | uint8_t | 1 | 0-2. |
| name | string | | |
| mesh | string | | Archive path. Length 0 means no mesh. |
| texture | string | | Archive path. Length 0 means no texture. |

Then `lodCount` times:

| Field | Type | Bytes | Notes |
|---|---|---|---|
| minDistance | int32_t | 4 | Raw. |
| mesh | string | | Archive path. |

Then, if the entry goes on, `lodCount` times a colour. Files from before v2.5.0 end at the LODs.

| Field | Type | Bytes | Notes |
|---|---|---|---|
| colour | uint8_t[3] | 3 | Red, green and blue. |
| hasColour | uint8_t | 1 | `1` draws the LOD in this colour, `0` uses the texture. |

`SetMesh` clears the LODs and replaces the collision box, so call it before `SetLOD`,
`SetAsTrigger` and `SetCollisionBox`.

### Point light

| Field | Type | Bytes | Notes |
|---|---|---|---|
| position | int32_t[3] | 12 | Raw values of a `psyqo::Vec3`. |
| radius | int32_t | 4 | Raw. |
| colour | uint8_t[3] | 3 | Red, green and blue. |
| advanced | uint8_t | 1 | `1` for an [advanced point light](../api/render.md#advanced-point-lights), `0` for a normal one. |
| name | string | | Can have length 0. |

There are at most 8 in a level, because the engine has room for 8 at once. Lights your game makes
itself take from the same 8. Loading a level removes every light that was there before, so make
your own after it.
