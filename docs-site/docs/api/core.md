---
title: Core
sidebar_position: 2
---

# Core

`src/core/` has the things you place in the world (game objects, billboards, particle emitters), the pool that backs them, and the in-engine debug tools.

All the managers on this page are members of `g_madnightEngine`, not static classes. See [Updating the Engine](../getting-started/updating-the-engine.md#v001-instance-based-managers) if you are coming from an older version.

## GameObject

`src/core/object/gameobject.hh`

A `GameObject` is a thing in the world: a position, a rotation, and optionally a mesh, a texture and a collision box. You never construct one yourself. Ask [`GameObjectManager`](#gameobjectmanager) for one and it hands you a pointer into its pool.

### Creating and setting up an object

Create the object, then give it a mesh and texture. `SetMesh` and `SetTexture` look the asset up by the name you loaded it under, so the asset has to be loaded already (see [Loading Assets](../getting-started/loading-assets.md)). The names are the archive paths.

```cpp
auto *street = g_madnightEngine.m_gameObjectManager.CreateGameObject(
    "STREET", {0, 0, 0}, {0, 0, 0}, GameObjectTag::ENVIRONMENT);
if (street != nullptr) {
  street->SetMesh("MODELS/STREET.MB");
  street->SetTexture("TEXTURES/STREET.TIM");
}
```

This is the pattern `src/game.cpp` uses. `CreateGameObject` returns `nullptr` when all 500 slots are taken, so check the result. An object with no mesh is skipped by the renderer, so it is invisible but still exists for lookups and collision.

Move and turn it with `SetPosition` and `SetRotation`. Both keep the object's collision box in step for you.

```cpp
street->SetPosition({0.05_fp, 0, 0.5_fp});
street->SetRotation(0, 1.0_pi, 0.25_pi);
```

`pos()`, `rotation()`, `mesh()`, `texture()`, `tag()`, `name()`, `nameHash()` and `id()` read the current state back. `skeleton()` gives the object [its own skeleton](./mesh-and-animation.md#skeleton--skeletoncontroller) to animate. `posPtr()` gives you a pointer to the position, which is what [`Camera::SetFollow`](./render.md#camera) wants.

### Level of detail

`SetLOD` gives an object a simpler mesh to use when it is far away, so it costs less to draw.

```cpp
pillar->SetMesh("MODELS/PILLAR0.MB");
pillar->SetTexture("TEXTURES/HALL.TIM");
pillar->SetLOD("MODELS/PILLAR1.MB", 2.5_ws); // from 5 m
pillar->SetLOD("MODELS/PILLAR2.MB", 6.0_ws); // from 12 m
```

Give it a colour as well, and it's drawn in that one colour instead of with the texture:

```cpp
pillar->SetLOD("MODELS/PILLAR2.MB", 6.0_ws, psyqo::Color{{.r = 120, .g = 110, .b = 100}});
```

That's a lot less work: one light calculation and one small GPU command for each face, and nothing is split up near the camera. Lights and fog still change the colour, but the whole face gets the same shade. The average colour of the texture is a good one to start with. The same mesh can be both LODs, with the texture first and in one colour further away.

The mesh from `SetMesh` is always the most detailed one, and is what you see up close. The distance is how far in front of the camera the object's position is, not counting how far it is to the side. The renderer picks the mesh every frame, so there is nothing else to call.

Things to know:

- Call `SetMesh` first. It clears any LODs the object had.
- An object can have two LODs (`MAX_LOD_COUNT`), in any order. `SetLOD` returns `false` if both are taken, or if the mesh isn't loaded. Load them all with the scene, like any other mesh.
- Every LOD uses the object's one texture, so lay out their UVs on the same image.
- Culling, lighting and the collision box all come from the main mesh. Keep the LODs about the same size as it.
- Going back to the more detailed mesh happens `0.5_ws` (1 m) closer than the distance you gave. This stops an object right at that distance from flickering between the two. It also means the distance has to be more than `0.5_ws`, or the object never goes back.
- Don't use LODs on animated objects. Only the main mesh is posed, so the LOD would stand still, and the main mesh's animation is still paid for while the LOD is showing.

If you can see the swap happen, use a longer distance, or keep the LOD's outline closer to the main mesh. The [tech demo](https://github.com/Forceh91/psyqo-madnight-engine/tree/main/tech-demo) does this for its pillars.

### Triggers

`SetAsTrigger(size)` marks an object as a trigger volume of the given size. A trigger needs no mesh.

```cpp
auto *door = g_madnightEngine.m_gameObjectManager.CreateGameObject(
    "door_trigger", doorPos, {0, 0, 0}, GameObjectTag::INTERACTABLE);
door->SetAsTrigger({1.0_ws, 2.0_ws, 1.0_ws});
```

That is all it does. The engine has no overlap-only response, so testing whether the player is inside the volume is up to you, with `door->obb()` and [`Collision::IsSATCollision`](./physics-and-collision.md#collision). [`Raycast`](./physics-and-collision.md#raycast) also works on triggers.

### Flags

There are two separate sets of per-object flags, and both take a bit number, not a mask. `SetFlag(3)` sets bit 3, it does not set the value 3.

`HasFlag`, `SetFlag`, `ClearFlag` and `ClearFlags` are yours. The engine never reads them, so use them for state like "already collected".

```cpp
constexpr uint32_t FLAG_COLLECTED = 0;
if (!coin->HasFlag(FLAG_COLLECTED)) {
  coin->SetFlag(FLAG_COLLECTED);
}
```

`HasRenderFlag`, `SetRenderFlag`, `ClearRenderFlag` and `ClearRenderFlags` take a `RenderFlags` value, and the renderer does read one of them:

| Flag | Effect |
| --- | --- |
| `RF_QUICK_ADVANCED_FOG` | When [advanced fog](./render.md#advanced-fog) is on, fog this object with one quad instead of drawing every face twice. See [Quick advanced fog](./render.md#quick-advanced-fog). |
| `RF_DISTANCE_CHECK` | Not used by anything yet. |

The renderer checks `RF_QUICK_ADVANCED_FOG` for each object when it draws it, and only while advanced fog is enabled. `RF_DISTANCE_CHECK` is never looked at, whether set or not. Whether an object is drawn at all depends only on whether its bounding sphere is on screen.

```cpp
hero->SetRenderFlag(RF_QUICK_ADVANCED_FOG);
```

`DestroyGameObject` resets the position, rotation, mesh, texture, tag, collision state, flags, render flags and quad type, and `CreateGameObject` clears the flags again, so an object made in a reused slot starts with none set.

### GameObjectTag

```cpp
enum GameObjectTag { NONE, ENVIRONMENT, INTERACTABLE, PORTAL, PORTAL_ENTRANCE, PORTAL_EXIT };
```

The tag is what you filter on with `GetGameObjectsWithTag`, and what [`Raycast::RaycastScene`](./physics-and-collision.md#raycast) tests against. Pass it as the last argument of `CreateGameObject`; it defaults to `NONE`.

### Collision box

`obb()` returns the object's oriented bounding box, which is what you hand to `IsSATCollision`. For a normal object the box size comes from the collision box baked into the mesh at export time, and the box follows the object when you call `SetPosition` or `SetRotation`. You do not update it yourself. If you set the mesh after the object is created, the box is built from that mesh at that point.

## GameObjectManager

`src/core/object/gameobject_manager.hh`

Owns a fixed pool of 500 `GameObject`s (`MAX_GAME_OBJECTS`) and is the only way to create or destroy one.

### Finding objects

```cpp
auto &objects = g_madnightEngine.m_gameObjectManager;

GameObject *player = objects.GetGameObjectByName("player");   // nullptr if there is none
const auto &walls = objects.GetGameObjectsWithTag(GameObjectTag::ENVIRONMENT);
for (auto *wall : walls) {
  CollisionTest result;
  if (g_madnightEngine.m_collisionHelper.IsSATCollision(player->obb(), wall->obb(), &result)) {
    player->SetPosition(player->pos() + result.mtv);
  }
}
```

Names are hashed, so lookup compares a 64-bit hash and returns the first match. Keep names unique. Both `GetGameObjectByName` and `GetGameObjectsWithTag` walk the whole pool, so look an object up once and keep the pointer rather than searching every frame.

:::caution[One shared result list]
`GetGameObjectsWithTag` and `GetActiveGameObjects` fill the same internal list. Do not keep the reference from one across a call to the other, and note that `RaycastScene` calls `GetGameObjectsWithTag` internally.
:::

### Removing objects

```cpp
g_madnightEngine.m_gameObjectManager.DestroyGameObject(crate);
```

This frees the slot and wipes the object. Do not use the pointer afterwards. `Dump()` destroys every object at once. You rarely call it yourself, because the file loader dumps game objects, billboards, particle emitters, meshes, textures, collision data and sounds for you when it starts a hard loading screen.

### Rendering only some objects

By default the renderer draws every live object. If you only want the ones in the current room, hand the manager a list:

```cpp
eastl::fixed_vector<GameObject *, 32> inRoom;
// ...fill it with the room's objects...
g_madnightEngine.m_gameObjectManager.SetRenderableGameObjects(
    eastl::span<GameObject *>(inRoom.data(), inRoom.size()));

// leaving the room: go back to rendering everything
g_madnightEngine.m_gameObjectManager.ClearRenderableGameObjects();
```

While a list is set, `GetActiveGameObjects()` returns that list instead of all live objects. Nothing in the engine sets one for you.

## Billboard

`src/core/billboard/billboard.hh`

A camera-facing quad with a position, a size, a colour and an optional texture. It needs no mesh, which makes it good for glows, light flares and simple sprites in 3D space. Create one with [`BillboardManager`](#billboardmanager).

```cpp
auto *glow = g_madnightEngine.m_billboardManager.CreateBillboard("torch_glow", torchPos, {1.0_ws, 1.0_ws});
if (glow != nullptr) {
  glow->SetColour({255, 200, 120});
}
```

With no texture it draws as a flat coloured quad. To texture it, pass the texture name and four UV corners:

```cpp
glow->SetTexture("TEXTURES/GLOW.TIM", uv); // uv is an eastl::array<psyqo::PrimPieces::UVCoords, 4>
```

The corners count from the image, not from its texture page. For a 16x16 image they are `{{{0, 0}, {15, 0}, {0, 15}, {15, 15}}}`.

`SetPosition`, `setSize` (note the lower-case `s`), `SetColour` and `SetUVCoords` change the rest. Set the colour yourself after creating a billboard rather than relying on the default.

Only the hash of the name is stored, so `Billboard` has no `name()`. Hold on to the name yourself if you need to display it.

## BillboardManager

`src/core/billboard/billboard_manager.hh`

A pool of 200 billboards (`MAX_BILLBOARDS`), created, destroyed and looked up the same way as game objects.

```cpp
auto &billboards = g_madnightEngine.m_billboardManager;
Billboard *glow = billboards.GetBillboardByName("torch_glow");
billboards.DestroyBillboard(glow);
```

`CreateBillboard` returns `nullptr` when the pool is full. `GetActiveBillboards()` lists the live ones.

## ParticleEmitter

`src/core/particles/particle_emitter.hh`

An emitter spawns short-lived particles around a point and moves them for you. A particle is a [`Billboard`](#billboard) that changes size, colour and velocity from a start value to an end value over its life. You never build particles yourself.

### Setting up an emitter

```cpp
auto *sparks = g_madnightEngine.m_particleEmitterManager.CreateParticleEmitter(
    "torch_sparks", torchPos, /*radius*/ 0.1_ws, /*per second*/ 8, /*lifetime secs*/ 2);
if (sparks != nullptr) {
  sparks->SetRotation({0, 0, 0});
  sparks->SetParticleTexture("TEXTURES/SPARK.TIM", uv);
  sparks->SetParticleSize({0.1_ws, 0.1_ws}, {0.02_ws, 0.02_ws});         // shrink over life
  sparks->SetParticleColour({255, 180, 60}, {80, 20, 20});               // orange to dark red
  sparks->SetParticleVelocity({0.0_ws, 0.5_ws, 0.0_ws}, {0.0_ws, 0.1_ws, 0.0_ws}); // rise, then slow
  sparks->Start();
}
```

The `Set*` calls with one value use it for both the start and the end. The two-value versions give the start and end values the particle blends between. The maximum number of live particles is `particlesPerSecond * lifetimeSecs`, so the example above never has more than 16.

Particles are 2D sprites by default, drawn at a size that scales with distance. `SetParticles2D(false)` switches to full 3D quads, which cost more.

A 2D particle that would be more than 30 pixels high on screen isn't drawn, so one right in front of the camera can't fill the view. A `0.1_ws` particle disappears when it's closer than about `0.4_ws`. If yours blink out near the camera, make them smaller or use 3D particles, which don't have this limit.

A texture is scaled to the size of the particle. Pass its corners in this order, which is right for both 2D and 3D: first `v = 0` on the left and right, then the largest `v` on the left and right. What the numbers count from is different:

- **2D:** from the top left of the texture page, so an image that isn't at the start of its page needs its position in the page added. Use the full size: a 16x16 image at the start of its page is `{{{0, 0}, {16, 0}, {0, 16}, {16, 16}}}`. If you only fill in the first corner, the texture is drawn at its own size and cropped to the particle.
- **3D:** from the image itself. Use the last pixel: `{{{0, 0}, {15, 0}, {0, 15}, {15, 15}}}`.

### Updating

Nothing in the engine calls `Process` on an emitter, so call it once per frame from your scene. The renderer only draws the particles an emitter currently has.

```cpp
void GameplayScene::frame() {
  uint32_t deltaTime = Renderer::Instance().Process();
  if (deltaTime == 0) return;

  sparks->Process(deltaTime);
  Renderer::Instance().Render();
}
```

`Stop()` stops new particles but the ones already alive finish their lifetime. `Start()` resumes spawning.

:::note[The deltaTime argument is not used]
`ParticleEmitter::Process` measures elapsed time from the GPU clock itself and ignores the `deltaTime` you pass. You still have to call it every frame, but passing a different value changes nothing.
:::

`CreateParticleEmitter` builds the emitter's rotation matrix from zero angles, so particles move along the velocities you set without a `SetRotation` call. Call `SetRotation` to point the emitter somewhere else.

By default particles are spawned at a random point on the edge of a flat circle of the emitter's radius (in the X/Z plane), not inside a sphere. `SetRotation` tilts the emitter so the circle and the particle velocities rotate with it.

Velocities are in world units per second, so `0.5_ws` moves a particle 1 m a second.

### Spawn area and velocity spread

```cpp
sparks->SetSpawnInsideRadius(true);                         // anywhere inside the circle
sparks->SetParticleVelocitySpread({0.1_ws, 0.05_ws, 0.1_ws}); // up to +/-0.1_ws a second on X and Z
```

`SetSpawnInsideRadius(true)` spawns particles anywhere inside the circle instead of on its edge. Each particle gets a random angle and a random distance from the centre, up to just under the radius. The distance is the larger of two random picks, which spreads particles evenly over the circle's area instead of bunching them in the middle. `SetSpawnInsideRadius(false)`, the default, goes back to the edge.

`SetParticleVelocitySpread(spread)` makes each particle's velocity a little different. When a particle spawns, each axis of its start velocity gets a random amount between `-spread` and `+spread` added, ends included, and its end velocity gets a second amount picked the same way. The default is `{0, 0, 0}`, no spread. Some things to know:

- The spread is in the same units as the velocity, world units per second. It is picked in the smallest fixed-point step, which for world space is 1/64 m a second.
- It is added after the emitter's rotation, so the X, Y and Z of `spread` are world axes. `SetRotation` does not turn it.
- The start and end amounts are picked separately, so a particle can drift one way at the start of its life and another way at the end.
- It is picked when a particle spawns, so changing it only affects particles spawned after the call. The same goes for `SetSpawnInsideRadius`.
- A negative spread value behaves the same as the positive one.

## ParticleEmitterManager

`src/core/particles/particle_manager.hh`

```cpp
auto &emitters = g_madnightEngine.m_particleEmitterManager;
ParticleEmitter *sparks = emitters.GetEmitterByName("torch_sparks");
emitters.DestroyParticleEmitter(sparks);
```

:::note[Up to 10 emitters at once]
`MAX_PARTICLE_EMITTERS` is 10. `CreateParticleEmitter` returns `nullptr` when all ten are in use, so destroy emitters you no longer need, for example when the player leaves a room. An empty slot costs no frame time; each live particle does.
:::

## Pool

`src/pool/pool.hh`

The managers share one small fixed-size pool type to hand out slots. You do not use it directly, but it explains a few behaviours:

- Creating something when every slot is taken returns `nullptr` (the pool reports `INVALID_POOL_ID`).
- An object's `id()` is its slot number. A free slot has `id() == INVALID_POOL_ID`.
- Freeing a slot makes its ID available again straight away, so an ID from a destroyed object can later belong to a new one.
- The pool does not clean up the object in a freed slot. Each manager's `Destroy*` function does that.

The game object, billboard, particle emitter, mesh, texture and sound managers all use it.

## PerfMonitor

`src/core/debug/perf_monitor.hh`

A small on-screen readout of the heap size, the frame rate and how many game objects were drawn out of the total (for example `FPS: 60 (12/40 GO)`), and of the renderer's per-frame bump allocator: the bytes one whole frame used, the most any frame has used since boot, and the size (`Bump: 17040 (peak 20112/130000)` in the tech demo). The allocator figure is read when `Process()` resets it, so it trails the screen by a frame or two. Call `Render(deltaTime)` last in your frame so it draws on top.

```cpp
void GameplayScene::frame() {
  auto &renderInstance = Renderer::Instance();
  uint32_t deltaTime = renderInstance.Process();
  if (deltaTime == 0) return;

  renderInstance.Render();
  g_madnightEngine.m_perfMonitor.Render(deltaTime);
}
```

It sets itself up the first time `Render` runs. The frame rate is averaged over 30 frames, so it updates a couple of times a second. The renderer fills in the game object counts for you.

## DebugMenu

`src/core/debug/debug_menu.hh`

An in-engine overlay for changing debug settings while the game runs. Press L1, L2, R1 and R2 all within 30 frames to open it (it watches for the buttons being released), and press Triangle to close it. Up and Down move between options, Left and Right change the selected one.

It has two options: a raycast distance from 1 to 10 (default 3), and a toggle for whether the performance readout shows. The engine initialises and draws the menu itself. Your game only reads the settings:

```cpp
auto &menu = g_madnightEngine.m_debugMenu;
Ray ray = {.origin = camera->pos(), .direction = camera->forwardVector(),
           .maxDistance = menu.RaycastDistance() * ONE_METRE};

if (menu.DisplayDebugHUD() && !menu.IsEnabled()) {
  g_madnightEngine.m_perfMonitor.Render(deltaTime);
}
```

`GameplayScene::frame` does exactly this: it skips the performance readout while the menu is open.

## Collision types

`src/core/collision_types.hh`

```cpp
enum CollisionType { SOLID, TRIGGER };
```

The three shapes the collision code works with are `OBB` (a centre, three axes and half-extents), `AABBCollision` (a min and a max corner) and the `CollisionType` above. [Physics & Collision](./physics-and-collision.md) shows how to use them.

## World units

`src/core/world_defs.hh`

```cpp
static constexpr psyqo::FixedPoint<> ONE_METRE = 0.5_ws;
```

One Blender unit is 2 m, so `1.0_ws` is 2 m and `ONE_METRE` is `0.5_ws`. Use `ONE_METRE` when you need a distance in metres, for example a ray length; `5.0_ws` is 10 m. To place things using the numbers Blender shows you, use the `_ws` literal from [Helpers](./helpers.md#world-space-literals), which also explains the scale convention. See the [Asset Pipeline Guides](../guides/overview.md) for how exported assets are scaled.
