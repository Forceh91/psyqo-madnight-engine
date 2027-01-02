---
title: "A Level from Blender, Step by Step"
sidebar_position: 2
---

# A Level from Blender, Step by Step

This builds a small storeroom in Blender and gets it running in the engine: walls and crates you can't walk through, an exit, and a worker who waves at you.

![The finished storeroom in the engine](./img/level-game.png)

You need Blender 4.2 or later, and Python to make the textures and build the game.

## Install the add-on

1. Download `madnight_blender.zip` from the [latest release](https://github.com/Forceh91/psyqo-madnight-engine/releases/latest). Don't unzip it.
2. In Blender, go to Edit > Preferences > Add-ons, open the menu in the top right corner, and pick Install from Disk.
3. Close the preferences and press N in the 3D view. There is a Madnight tab on the side.

To update it later, install the new zip over it.

## Model the scene

![The storeroom in Blender, with the Madnight tab open](./img/level-scene.png)

Model it any way you like. A few things matter to the engine:

- **Size:** 1 Blender unit is 2 metres. The storeroom is 8 by 6 units and the worker is just under 1 unit tall.
- **Textures:** give each material an Image Texture node. Images are square and at most 256 pixels wide, and a texture can't repeat across a face. Cut a wall into squares, and let each square show the whole image.
- **Faces:** the engine only draws the front of a face, so make the walls of a room face inwards. Turn on Backface Culling in the viewport shading menu to see what you'll get.
- **Copies:** duplicate crates with Alt+D and not Shift+D. The copies then share one mesh, so it's stored and loaded once.
- **Names:** an object keeps its name in the engine, up to 31 characters. That's how your code finds it.

An animated character is a mesh with an armature. Each vertex follows one bone, the one with the most weight.

:::caution
Blender doesn't save an action that nothing uses. If a character has more than one, turn on the shield next to the name of each in the Action Editor, or the others are gone the next time you open the file.
:::

## Best practices

### How big to make faces

Start with walls and floors of 1 by 1 unit, which is 2 by 2 metres, and don't go smaller without a reason.

![The same corner with faces of 2, 1 and 0.5 units](./img/level-face-size.png)

On the left the faces are 2 units wide, and the bricks bend this close to the wall. At 1 unit, in the middle, that's gone. At 0.5 units, on the right, you can hardly tell the difference, but it takes a lot longer to draw.

Here's the storeroom with each size. The time is for drawing everything in it, crates and shelf included:

| Face size | Faces in the room | Time per frame |
|---|---|---|
| 2 units (1.5 high on the walls) | 32 | 13 ms |
| 1 unit | 108 | 16 ms |
| 0.5 units | 432 | 26 ms |
| 0.25 units | 1728 | 62 ms |

A game at 30 FPS has 33 ms for a frame, and 17 ms at 60 FPS. That's for everything, so your own code has to fit in there too.

- Half the size is four times the faces.
- Use bigger faces where the camera never gets close, such as a high ceiling or a wall behind a fence.
- The engine already splits faces near the camera, so you don't have to do that in Blender.

These times are the processor's, measured on a console as the average of four places in the room. The GPU kept up with all four sizes. PCSX-Redux comes within 3 ms of these, so you can use it to compare your own rooms.

### How many objects to make

Every object costs a little time, even a small one. In PCSX-Redux, the same room in 2 objects took 17 ms, in 13 it took 18 ms, and in 68 it took 21 ms. Lights cost extra for each object they reach.

So leave the split step on Automatic Size, and only make the pieces smaller where the lighting needs it.

### Don't put things flat against a wall

![The door with the wall behind it, and with a gap in the wall](./img/level-door.png)

The PlayStation draws whole faces from back to front, and it can't tell which of two is in front when they're this close together. On the left, parts of the wall are drawn over the door. On the right, the faces of the wall behind the door are deleted.

Do the same for posters, windows and signs, or make them part of the wall's own texture. It's also less to draw.

### Delete what nobody sees

The bottom of a crate and the back of a shelf against the wall still take time and memory. Delete those faces. For things you see from far away, use a [LOD](#lods-simpler-meshes-for-far-away).

## Make the textures

The engine loads TIM files, and each needs its own place in video memory. The [TIM tool](https://tools.psx.dev/timweb/) lets you drag them into place and export them. Or use the script, with the place of the image after `-x` and `-y`, and the place of its colours after `-c` and `-d`:

```bash
python3 madnight_engine/tools/tim_creator.py brick.png -o assets/TEXTURES/BRICK.TIM --quantize 16 -x 336 -y 0 -c 16 -d 240
```

The storeroom has five images of 64 by 64 pixels with 16 colours. An image like that is 16 wide in video memory, so they fit side by side:

| Image | `-x` | `-y` | `-c` | `-d` |
|---|---|---|---|---|
| `FLOOR.TIM` | 320 | 0 | 0 | 240 |
| `BRICK.TIM` | 336 | 0 | 16 | 240 |
| `CRATE.TIM` | 352 | 0 | 32 | 240 |
| `DOOR.TIM` | 368 | 0 | 48 | 240 |
| `WORKER.TIM` | 384 | 0 | 64 | 240 |

If the script says the image has too many colours, reduce them first, see [Textures](overview.md#textures). [Placing textures in VRAM](../api/textures.md#placing-textures-in-vram) has the rules for bigger ones.

Put them in a `TEXTURES` folder inside your game's assets folder.

## Go through the steps

The tab goes from top to bottom. A step has a tick when there is nothing left to do, and a warning when something needs fixing. You can go back to any of them, in any order.

### 1. Assets Folder

Pick the folder your game's files are in. Everything is written into it.

If you build your disc from a `toc.json`, pick that too, and new files get added to it. `make_image.py` and the templates pack the whole folder, so leave it empty for those.

### 2. Textures

![The textures step, with one texture it can't find](./img/level-textures.png)

This lists every material in the scene and the texture it will use. Without a name of your own, that's the name of the image: `brick.png` becomes `TEXTURES/BRICK.TIM`.

You can type another name. It's the name in the engine, so `DOOR`, and not where the file is on your computer. Here there's a typo in one, so it isn't found.

It also warns you when two textures are in the same place in video memory.

### 3. Split

![The split step, before and after splitting the room](./img/level-split.png)

An object has one texture and at most 999 faces, and lights treat it as a whole. The room has two textures, so it has to be split. Press Split and it's cut into pieces.

- To split something that doesn't need it, for better lighting, select it first.
- The pieces all have their origin in the same place. That's right, the room's own shape puts them where they belong.
- The room itself is still there, hidden. To change it, press the arrow next to it to put it back together, edit it, and split it again.

### 4. Objects

![The objects step, with the exit set up as a trigger](./img/level-objects.png)

Go through your objects with Next, and set what each is for. Most can stay as they are.

The storeroom has an empty called `exit` in front of the door, shown as a cube. With Box set to Trigger, nothing is stopped by it, and your game can check when the player is inside. The tag lets your code find it. With Box Size at 0, the trigger is as big as the empty.

Untick an object to leave it out of the level. These are always left out:

- hidden objects.
- anything in a collection called `COL`, or with a name that starts with `col_`. They're shapes for the collision.
- a mesh picked as another object's LOD. It's exported with that object, see below.

#### LODs: simpler meshes for far away

![The shelf's LOD on the left, the shelf on the right, and the shelf's settings](./img/level-lod.png)

A LOD (level of detail) is a simpler mesh that the engine draws in place of an object when it's far away. You see less detail from there anyway, and fewer faces are faster to draw. The shelf on the right has 42 faces. The one on the left has 13: it has no back legs, backs or undersides.

To give an object a LOD:

1. Duplicate it with Shift+D. Don't use Alt+D here, or you'd be editing both.
2. Take faces out of the copy. Keep its outline and size close to the original, so you don't notice the swap.
3. Select the original, and pick the copy as its LOD 1.
4. Set From to how far away the LOD takes over, in Blender units. At 5, that's 10 metres from the camera.

Once there's a LOD 1, you can pick a LOD 2 for even further away.

Tick One Colour to draw a LOD without the texture. That takes about a third less time than the same LOD with it. The add-on picks the average colour of the texture, and you can change it.

![The shelf's LOD from 6 units away, with the texture and in one colour](./img/level-lod-colour.png)

Lights and fog still work on it. Without a light every face has the same shade, so keep this for things that are far away or that have one main colour.

- It doesn't matter where the LOD stands in Blender. In the game it's always in the place of the original, so you can move it out of the way or hide it.
- It uses the texture of the original, so keep the same material and UVs.
- Don't give one to an animated character. The LOD wouldn't move.

[Level of detail](../api/core.md#level-of-detail) explains what the engine does with them, and how to set them from code.

#### Lamps

![A lamp over the crates in Blender, its settings, and the room in the game](./img/level-lamps.png)

Add a lamp with Shift+A > Light > Point and move it where you want it. It's in the game when you export, without any code.

- **Colour** is how bright it is too. A darker colour is a weaker lamp, and the Power in Blender's own settings does nothing.
- **Radius** is how far the light reaches, in Blender units. Select the lamp and you see it as circles. The light is strongest at the lamp and fades to nothing there.
- **Advanced** lights every corner of a face on its own, so you get a pool of light on the floor. Untick it for a lamp that your game moves or flickers, because that's a lot faster. It also takes memory for every face it reaches. [Advanced point lights](../api/render.md#advanced-point-lights) has the difference in milliseconds.

A level can have 8 lamps, and at most 3 of each kind light the same object. Lights you make in code count too, and loading a level removes the ones from before, so make yours after it. Only point lights work. The add-on warns you about suns, spots and areas, and you can untick one that you only use in Blender.

Everything also gets some light from all sides, the ambient colour. Make it darker when your scene starts, or the lamps hardly stand out. The picture has this:

```cpp
#include <render/lighting.hh>

Lighting::instance().SetAmbientColour({56, 56, 56}); // 128 is normal
```

A new Blender file already has a lamp in it. Delete it if you don't want it in your level.

### 5. Collision and 6. Animations

![The collision and animations steps](./img/level-animations.png)

Both are made when you export, so there's often nothing to do here.

Collision comes from the meshes in the level, without the triggers and the characters. To make the shapes yourself, put them in a collection called `COL`. See [COLBIN](colbin.md) for the options.

Untick the animations you don't need. They're loaded with the level, and the tab tells you how much memory they take.

If your player is in every level, export the player from a .blend file of its own and [keep that file loaded](../api/mesh-and-animation.md#keeping-a-file-loaded).

### 7. Export

![The export step after exporting](./img/level-export.png)

Give the level a name and press Export Level. Your assets folder now has:

| File | What it is |
|---|---|
| `STOREROOM.SCN` | the list of everything below, and the only one you load yourself |
| `LEVELS/STOREROOM.LVL` | where every object stands |
| `MODELS/*.MB` | the meshes |
| `COLBIN/STOREROOM.CB` | the collision |
| `ANIMS/STOREROOM.AB` | the animations |

When you change something, press Export Level again. If you only moved things, untick Export Meshes and it's a lot faster.

## Load it in your game

The quickest start is the [game object template](https://github.com/Forceh91/psyqo-madnight-engine/tree/main/templates/game-object), which packs its `assets` folder when you build it. Empty that folder, and put everything from above in it.

Load the scene file in `src/entry.cpp`, in place of the hero:

```cpp
eastl::vector<LoadQueue> queue = {{"STOREROOM.SCN", LoadFileType::SCENE}};
co_await g_madnightEngine.HardLoadingScreen(eastl::move(queue), new GameObjectScene());
```

The objects are all there when your scene starts. In `src/scenes/game_object.cpp`, take out the three lines that make the hero, and make the worker wave:

```cpp
auto* worker = g_madnightEngine.m_gameObjectManager.GetGameObjectByName("worker");
auto* wave = g_madnightEngine.m_animationManager.GetAnimationFromName("WAVE");
if (worker != nullptr) {
	g_madnightEngine.m_skeletonController.SetAnimation(worker->skeleton(), wave);
}
```

Then put the camera in the room. The engine's axes are not Blender's: X is the same, Blender's Y is the engine's Z, and up is minus Y. So `(0, -2, 1.2)` in Blender is this, the first of the `CAMERA_POSITIONS` at the top of the file:

```cpp
{0, -1.2_ws, -2.0_ws}, // fixed
```

And `m_heroCameraPos` in `game_object.hh` is what it looks at:

```cpp
psyqo::Vec3 m_heroCameraPos = {0, -0.9_ws, 1.5_ws};
```

Build it with `make` and run it. There's your storeroom.

## If something is wrong

| What you see | What to check |
|---|---|
| Export Level is greyed out | Pick your assets folder in step 1. |
| A wall is missing | Its faces point the wrong way. In Edit Mode, select them and use Mesh > Normals > Flip. |
| A texture looks scrambled | Something else is in the same place in video memory. Step 2 warns about the textures in this level, but not about your fonts and HUD. |
| Textures bend up close | That's the console. The engine already splits faces near the camera into smaller ones to make up for it, except on animated characters. If you still see it, [use smaller faces](#how-big-to-make-faces). |
| The game can't find a file | With a `toc.json`, every file has to be in it. Pick it in step 1 and export again. |
| Lamps hardly do anything | Make the [ambient colour](#lamps) darker, or the Radius bigger. |
| An object isn't there | It's hidden in Blender, or unticked in step 4. |
| A character doesn't move | Call `SetAnimation`, with the name of the animation spelled as in Blender. |
