---
title: Render
sidebar_position: 3
---

# Render

`src/render/` — camera, the renderer itself, lighting/fog state, colour constants, and 2D clipping helpers.

## Camera

`src/render/camera.hh`

Supports three modes, switchable at runtime:

```cpp
enum CameraMode {
  FIXED,     // camera doesn't move on its own; LookAt still works. Good for cutscenes —
             // recommended to take input control away from the player in this mode.
  FOLLOW,    // orbits a tracked position at a set distance (third-person); LookAt is called
             // automatically each frame.
  FREE_LOOK, // player has full control over rotation (first-person style); you're responsible
             // for updating position yourself as the player moves.
};
```

```cpp
class Camera final {
public:
  Camera();
  Camera(psyqo::Vec3 pos);
  Camera(psyqo::FixedPoint<12> x, psyqo::FixedPoint<12> y, psyqo::FixedPoint<12> z);

  const psyqo::Vec3 pos(void) const;
  const psyqo::Vec3 *posPtr(void) const;
  const CameraAngle *angle(void) const;
  const psyqo::Vec3 forwardVector(void) const;
  const psyqo::Vec3 rightVector(void) const;
  const psyqo::Vec3 upVector(void) const;
  const psyqo::Matrix33 &rotationMatrix(void);
  psyqo::Matrix33 inverseRotationMatrix(void);

  void Process(uint32_t deltaTime);
  void SetPosition(psyqo::FixedPoint<> x, psyqo::FixedPoint<> y, psyqo::FixedPoint<> z);
  void SetPosition(psyqo::Vec3 pos);
  void SetAngle(psyqo::Angle x, psyqo::Angle y, psyqo::Angle z);
  void SetAngle(CameraAngle angle);

  void SetFixed(void);
  void SetFixed(psyqo::Vec3 pos);
  void SetFixed(psyqo::Vec3 pos, CameraAngle angle);
  void ClearFixed(void); // returns to the previously set mode

  // pos: pointer to what you want to track (e.g. player position).
  // keep distance small: 128 raw units is 1.0_ws, which is 2 m.
  // forces FOLLOW mode; only takes effect while in that mode.
  void SetFollow(psyqo::Vec3 *pos, psyqo::FixedPoint<> distance);
  void SetFollow(psyqo::Vec3 *pos, psyqo::Vec2 offsetPos, psyqo::FixedPoint<> distance);
  void ClearFollow(void); // stops following, becomes a fixed camera

  void SetFreeLook(void);
  void SetFreeLook(psyqo::Vec3 pos);
  void SetFreeLook(psyqo::Vec3 pos, CameraAngle initialAngle);
  void SetFreeLookMaxAngles(CameraMaxAngle maxAngles); // defaults to ±0.5_pi (±90°), y has no limit
  void ClearFreeLook(void); // becomes a fixed camera

  void LookAt(const psyqo::Vec3 *target);

  const psyqo::Vec3 SwingTarget(void) const;
  void SetSwingTarget(const psyqo::Vec3 &target);

  const CameraAngle OrbitAngle(void) const;
  void SetOrbitAngle(const CameraAngle &angle);
  void UpdateOrbitAngles(psyqo::Angle xDeltaAmount, psyqo::Angle yDeltaAmount);
  void UpdateOrbitAngles(psyqo::Angle xAmount, psyqo::Angle yAmount, uint32_t deltaTime);
  void ResetOrbitAngles(void);

  void UpdateAngles(psyqo::Angle xDeltaAmount, psyqo::Angle yDeltaAmount, psyqo::Angle zDeltaAmount);
  void UpdateAngles(psyqo::Angle xDeltaAmount, psyqo::Angle yDeltaAmount, psyqo::Angle zDeltaAmount, uint32_t deltaTime);
};
```

### Switching modes

- **`FOLLOW` mode + orbit:** set a tracked position with `SetFollow`, then feed player input into `UpdateOrbitAngles` each frame to let the player orbit the camera around that position — this is the standard third-person setup.
- **`FREE_LOOK` mode:** feed input into `UpdateAngles`; you still need to call `SetPosition` yourself as the tracked entity (e.g. the player) moves, since the camera doesn't follow anything automatically in this mode.
- The `deltaTime`-suffixed overloads of `UpdateAngles`/`UpdateOrbitAngles` scale the rotation delta by frame time; the non-`deltaTime` overloads expect an already-scaled delta.
- `SetFixed`/`SetFreeLook`/`SetFollow` are mutually exclusive — switching modes updates `m_cameraMode`, and `ClearFixed` restores whichever mode was active before the most recent `SetFixed` call.
- `LookAt` sets `angle()` to match where it points the camera, and `FOLLOW` calls it every frame. So `SetFreeLook()` or `SetFixed()` without an angle keep the current view, and `UpdateAngles` turns the camera on from there. To start a mode facing something, call `LookAt` right after switching.
- `UpdateAngles` turns left and right all the way around, and stops at 90 degrees up or down. `SetFreeLookMaxAngles` changes that. The limits count from an angle of 0, which looks along +Z, so with a `maxY` below 1.0_pi a camera facing further round than that is pulled back on the next `UpdateAngles`.

### Third-person orbit camera

An orbit camera driven by the right stick:

```cpp
Camera camera;
camera.SetFollow(player->posPtr(), /*distance*/ 3.0_ws);
Renderer::Instance().SetActiveCamera(&camera);

// per-frame, feeding controller input into the orbit
auto rx = g_madnightEngine.m_controllerHelper.GetNormalizedAnalogStickInput(pad, ControllerHelper::RightStickX);
auto ry = g_madnightEngine.m_controllerHelper.GetNormalizedAnalogStickInput(pad, ControllerHelper::RightStickY);
camera.UpdateOrbitAngles(ry * ORBIT_SPEED, rx * ORBIT_SPEED, deltaTime);
camera.Process(deltaTime); // recalculates orbit position + LookAt
```

### First-person free-look

Driven by the same stick input, with you owning position updates:

```cpp
camera.SetFreeLook(player->pos());
camera.UpdateAngles(ry * LOOK_SPEED, rx * LOOK_SPEED, 0, deltaTime);
camera.SetPosition(player->pos()); // camera doesn't follow on its own in this mode
```

### A static camera

`FIXED` is the default mode, so a menu/cutscene camera that never moves needs nothing beyond construction and an angle:

```cpp
m_camera = new Camera(psyqo::Vec3{22.5_ws, -1.75_ws, -2.5_ws});
m_camera->SetAngle({0, 1.0_pi, 0}); // face back along Z
instance.SetActiveCamera(m_camera);
```

### A fixed camera that tracks the player

A pattern seen in shipped game code: a `FIXED` camera that tracks a target's X/Z position every frame while you drive rotation manually — a lighter-weight alternative to `FOLLOW`/`FREE_LOOK` when you don't need true orbiting, just a camera that stays behind the player and lets them look around:

```cpp
m_camera->SetFixed({0, -1.0_ws, 0}, {0, 0, 0});

// per-frame:
int rotationX = 0, rotationY = 0;
if (input.isButtonPressed(pad1, psyqo::AdvancedPad::L2)) rotationY = -128;
if (input.isButtonPressed(pad1, psyqo::AdvancedPad::R2)) rotationY = 128;

auto rx = g_madnightEngine.m_controllerHelper.GetNormalizedAnalogStickInput(pad1, ControllerHelper::RightStickX);
auto ry = g_madnightEngine.m_controllerHelper.GetNormalizedAnalogStickInput(pad1, ControllerHelper::RightStickY);
// GetNormalizedAnalogStickInput already checks the pad is connected/analog but does not provide any deadzone checks
// `ANALOG_STICK_DEADZONE`, `_X` and `_Y` are provided as sane starting values for a game to apply itself, deliberately,
// so the threshold stays the game's decision rather than the engine's.
if (rx != 0 || ry != 0) {
    rotationX = ry;
    rotationY = rx;
}

auto pos = m_character->posPtr();
m_camera->SetPosition(pos->x, -0.75_ws, pos->z); // follow the player on X/Z every frame

auto angle = m_camera->angle();
auto pitch = angle->x + (rotationX >> 5) * 0.005_pi * deltaTime;
m_camera->SetAngle(eastl::clamp(pitch, -0.3_pi, 0.3_pi), angle->y + (rotationY >> 5) * 0.005_pi * deltaTime, angle->z);
```

### How follow mode orbits

- `FOLLOW` mode recomputes position via `CalculateOrbitPosition()` every `Process()` call — it derives forward/right/up from `m_orbitAngle` and steps back from the tracked point by `distance`, so orbiting is really just "point the camera, then back up".
- Orbit pitch is clamped tighter than yaw (`±0.21π` vs full `±π`) to stop the camera flipping over the top/bottom of whatever it's orbiting.

## Renderer

`src/render/renderer.hh`

Singleton owning the GPU ordering tables, per-frame bump allocator, and all high-level draw calls. Built around `psyqo::OrderingTable` (depth-sorted draw commands) and a per-frame [`psyqo::BumpAllocator`](https://github.com/grumpycoders/pcsx-redux) (no per-frame heap allocation — everything is carved out of a fixed 130,000-byte arena, doubled across the two frame buffers).

```cpp
class Renderer final {
public:
  static void Init(psyqo::GPU &gpuInstance);
  static Renderer &Instance();

  void StartScene(void);
  void VRamUpload(const uint16_t *data, int16_t x, int16_t y, int16_t width, int16_t height);
  // same, written by the cpu instead of dma, for uploads during `prepare` where dma never completes
  void VRamUploadImmediate(const uint16_t *data, int16_t x, int16_t y, int16_t width, int16_t height);

  // must be called once per scene frame; returns the delta time.
  // if deltaTime comes back 0, it's recommended to early-return rather than render.
  uint32_t Process(void);

  void Render(void);
  void Render(uint32_t deltaTime);
  void Clear(psyqo::Color clearColour = Lighting::instance().GetFogColour());
  void RenderSprite(const TimFile *tim, const psyqo::Rect rect, const psyqo::PrimPieces::UVCoords uv);

  void SetActiveCamera(Camera *camera); // set one before rendering a 3D scene
  const Camera* ActiveCamera(void) const;

  void SetFogColour(const psyqo::Color &colour);
  const bool& IsSimpleFogEnabled(void) const;

  psyqo::GPU &GPU();
  FontBin *SystemFont();

  // how much of the per-frame arena the last finished frame used, and the most any frame has used since boot
  uint32_t LastFrameAllocatorBytes(void) const;
  uint32_t PeakAllocatorBytes(void) const;
};
```

Key constants (`src/render/renderer.hh`):

| Constant | Value | Purpose |
| --- | --- | --- |
| `ORDERING_TABLE_SIZE` | 3,000 | Depth buckets in each frame's ordering table |
| `BUMP_ALLOCATOR_BYTES` | 130,000 | Per-frame draw-command arena (x2 for double buffering). 5,000 of it is for text: 20 bytes per glyph drawn and 8 per `Print` |
| `SUBDIVISION_MIN_DISTANCE` | 1 | A face is only subdivided if at least one corner's view-space depth is this or more |
| `SUBDIVISION_MAX_DISTANCE` | 750 | and at least one corner's view-space depth is this or less. Subdivision reduces perspective warping on large textured quads/tris |
| `SUBDIVISION_SCREEN_CUTOFF` | 32 | A node whose longer side on screen is under this many pixels is not split further (0 turns it off) |
| `SUBDIVISION_MAX_DEPTH` | 2 | How many times a face can be split |

### The per-frame flow

Call `StartScene()` once from your scene's `start()`, then each frame call `Process()` to get `deltaTime`, update your game objects/scene, then `Render(deltaTime)` to flush the ordering table to the GPU. `Render()` clears the screen itself (see [Clear colour](#clear-colour)), so `Clear()` is only needed in frames that draw without it. `Renderer` draws whatever `GameObjectManager::GetActiveGameObjects` returns each frame (see [Core](./core.md#gameobjectmanager) on the renderable-objects subset, which currently isn't wired up to anything); visibility is culled per-object against the camera via `IsGameObjectVisible` internally, using each object's bounding sphere. While fog is on, an object whose bounding sphere is entirely past the far fog distance is culled too.

Ambient colour, the clear colour and fog are all applied by the renderer but configured through `Lighting`; see [Lighting](#lighting) and [Fog](#fog) below.

A minimal scene loop:

```cpp
void GameplayScene::start(StartReason reason) {
  Renderer::Instance().StartScene();
  m_camera = new Camera();
  Renderer::Instance().SetActiveCamera(m_camera);
}

void GameplayScene::frame() {
  auto &renderInstance = Renderer::Instance();
  uint32_t deltaTime = renderInstance.Process();
  if (deltaTime == 0) return; // nothing to do this call

  m_camera->Process(deltaTime);
  renderInstance.Render(deltaTime); // draws every renderable game object, billboard, and particle
}
```

### Frame timing, draw order and sprites

- `Process()` diffs `m_gpu.getFrameCount()` against the last call and returns 0 if nothing's changed yet — that's the "early return on 0" the header comment recommends, and it's how the engine avoids doing GTE/render work more than once per actual display refresh.
- `Process()` also starts the frame's bump allocator again, so anything drawn from it (text, for instance) can be added anywhere between `Process()` and the end of the frame, including in scenes that never call `Render()`.
- `Render()` walks game objects, then billboards, then particles, all against the _same_ per-frame ordering table — draw order between those three categories is fixed, not something you control per-call.
- `RenderSprite` draws a single 2D sprite, a region of a `TimFile` given by `uv` and placed at `rect`, straight to the screen, outside the ordering table. Up to 40 `RenderSprite` calls are supported per frame: `m_tpages`/`m_sprites` are fixed 40-entry arrays, indexed by `m_currentSpriteFragment`, which resets once per frame inside `Process()`.

:::caution[Bump allocator exhaustion is unguarded outside the subdivision path]
`OrderingTable::insert` clamps silently to a valid bucket in its default `Safe` mode. `BumpAllocator::allocateFragment`, used for the per-frame 130,000-byte arena, behaves the opposite way in its default `Safe` mode: it calls `Kernel::assert` and hard-crashes once the arena is exhausted. `SubdivideTexturedQuad`/`SubdivideTexturedTriangle` check `remaining()` first and fall back to inserting the polygon unsubdivided when there isn't room; the plain per-object, per-billboard, and per-particle fragment allocations elsewhere in `RenderGameObjects`/`RenderBillboards`/`RenderParticles` don't, so a scene that overflows the arena outside the subdivision path will assert.
:::

:::note[Removed]
`RenderLoadingScreen` is gone — the built-in loading scene now just calls `Clear()` and prints its own percentage text with a `FontRenderer` on `SystemFont()`, rather than the renderer owning a dedicated loading-screen draw call. See [Helpers → FileLoader](./helpers.md#fileloader) for the loading flow this feeds into.
:::

### Text and the system font

`SystemFont()` returns the font built into the engine. Print with it, or with a font of your own, through a `FontRenderer`:

```cpp
FontRenderer text(Renderer::Instance().SystemFont());
text.Print("PAUSED", {10, 10}, COLOUR_WHITE); // after Render()
```

The system font uses the 64x48 block of VRAM at `{960, 256}`, so keep that free. [Fonts & Text](./fonts.md) covers alignment, word wrap, text in the world and loading your own fonts.

## Lighting

`src/render/lighting.hh`

`Lighting` is a singleton, reached through `Lighting::instance()`, that holds the settings the renderer reads while it draws: the ambient colour, the fog colour (which is also the colour the screen is cleared to), and which fog mode is on. None of it belongs to a scene, so whatever you set stays set across scene switches until you change it.

### Ambient colour

The ambient colour scales the colour of everything the renderer draws: every vertex colour on a mesh face, and the colour of every billboard and particle, is multiplied by it before it reaches the GPU. Each channel works as a scale where 128 means "leave it alone", so:

- the default, `{128, 128, 128}`, draws everything exactly as authored;
- `{64, 64, 64}` draws everything at half brightness;
- `{96, 96, 128}` darkens red and green but keeps blue, for a cool night-time cast.

It is a flat scale, not a light. There's no direction and no per-object setting, so every face in the scene is scaled by the same amount. Use it to set the mood of a level (a dark cave, a red alarm state) or to fade a scene in or out.

The renderer reads it every time it draws, so you can change it whenever you like, including in the middle of a scene, and the change shows up on the next frame. There's no `Renderer` wrapper for it; set it on `Lighting` directly:

```cpp
auto &lighting = Lighting::instance();
lighting.SetAmbientColour({96, 96, 128}); // night: darker, with a blue cast

// later, back to the colours as authored
lighting.SetAmbientColour({128, 128, 128});
```

On mesh faces it's free: the GTE adds it as part of the same command that applies point lights and fog. Billboards and particles still pay a multiply and a shift per colour channel on the CPU. It's applied whether fog is on or not.

### Clear colour

There is no separate background colour. At the start of every `Render()` the screen is cleared to the fog colour, whether fog is turned on or not, so with fog off the fog colour is simply your background colour. It starts out black.

To change it, set the fog colour:

```cpp
Renderer::Instance().SetFogColour({40, 60, 120}); // a blue sky behind everything, no fog involved
```

`Render()` does its own clearing, so a frame that calls it never needs `Clear()`, and a colour passed to `Clear()` in the same frame won't show, because `Render()` reuses the same clear command with the fog colour. `Clear()` is for frames that draw without `Render()`, the way the built-in loading scene clears the screen and then prints its progress text. With no argument it clears to the fog colour; pass a colour to use a different one for that frame:

```cpp
Renderer::Instance().Clear();          // fog colour
Renderer::Instance().Clear({0, 0, 0}); // black, this frame only
```

### Point lights

A point light has a position, a radius and a colour. It lights the faces of any mesh whose bounding sphere reaches into its radius, on the faces that point towards it, fading from full strength at the light to nothing at the edge of the radius. Up to `MAX_POINT_LIGHTS` (8) can exist at once:

```cpp
auto &lighting = Lighting::instance();

PointLight *lamp = nullptr;
if (!lighting.CreatePointLight({0, -3.0_ws, 5.0_ws}, 8.0_ws, {255, 160, 64}, &lamp)) {
  // all 8 slots are in use
}

lamp->pos.x += 0.1_ws; // move it, change the colour or radius whenever you like

lighting.DestroyPointLight(lamp); // lamp is set to nullptr
```

The colour works on the same scale as the ambient colour, 128 being "normal" and 255 about double. A face's final colour is its vertex colour times (ambient + every light reaching it), clamped to 255 per channel, so a bright light over a bright ambient washes out to white.

Things to know:

- **Lighting is worked out once per object.** For each game object the renderer picks the 3 closest lights in range (`MAX_POINT_LIGHTS_PER_OBJECT`), measured from the centre of the mesh's bounding sphere, and works out one direction and one strength per light for the whole object. Faces then differ only by which way they point. That's right for small objects, but a big mesh lit by a nearby light gets the same strength on every face, near or far. Split large level geometry into chunks around the size of your light radius if you want a light to fall off across it, or use an [advanced point light](#advanced-point-lights).
- **Meshes need normals.** A face with no normals only gets ambient. Tick Normals when exporting the OBJ; `obj-to-meshbin.py` warns when they're missing.
- **The radius can be up to 256 units.** A bigger one counts as 256.
- **Lights outlive scenes**, like the rest of `Lighting`. Call `DestroyAllPointLights()` when a scene ends if the next one shouldn't keep them. Loading a [level file](../guides/levelbin.md) does it for you, so create your own lights after that.
- **Pointers can go stale.** `DestroyPointLight` nulls the pointer you pass it, but `DestroyAllPointLights` can't reach your copies, and a freed slot is reused by the next `CreatePointLight`. Drop your pointers when you destroy everything.
- Subdivided faces are lit at their original corners; the pieces in between take the blended colour.

If you never change or destroy a light, pass `nullptr` in place of `&lamp`.

`GetPointLights()` returns all 8 slots, unused ones included, so check `active` before using one.

#### Advanced point lights

An advanced point light lights every corner of a face on its own, from where that corner is. It makes a proper pool of light on a wall or a floor, also when that's one big mesh:

![The same lamp as a point light and as an advanced one](./img/advanced-point-light.png)

Pass `true` at the end of `CreatePointLight` to get one. Everything else works the same:

```cpp
lighting.CreatePointLight({0, -2.2_ws, 0.5_ws}, 4.0_ws, {255, 180, 90}, &lamp, true);
```

The light at each corner is kept, and only worked out again when a light or the object moves or changes. So one that stays put costs about as much as a normal point light, and one that moves costs a lot more. This is what they add to a room of 108 faces with some crates, a shelf and a character in it, on a console. Without lights it takes 16.1 ms:

|                                 | 1 light | 3 lights |
| ------------------------------- | ------- | -------- |
| Point light                     | 1.0 ms  | 2.2 ms   |
| Advanced, staying put           | 1.3 ms  | 2.2 ms   |
| Advanced, moving in every frame | 7.5 ms  | 14.2 ms  |

- **Use them for lamps that stay where they are.** For one that moves, keep the radius small: only the objects it reaches are worked out again. Changing the colour or the radius counts as well, so a flickering light costs as much as a moving one.
- **The light only exists at the corners.** A small light in the middle of a big face doesn't show up. Faces of 1 by 1 unit work well with a radius of 2 units or more.
- **They take memory:** 8 bytes for each corner, so 32 for a quad, and about 200 for the object. It's allocated the first time an advanced light reaches an object that's on screen, and freed with the object. If there's no memory left, the object is drawn without them.
- An object takes the 3 closest advanced lights, on top of its 3 closest normal ones. Both kinds share the `MAX_POINT_LIGHTS` slots.
- A character is lit in the pose it was modelled in, so moving an arm towards a light doesn't make it brighter.

### Reference

```cpp
class Lighting {
public:
  static Lighting &instance();

  const bool &IsSimpleFogEnabled(void) const;
  void EnableSimpleFog(void);
  void DisableSimpleFog(void);

  const bool &IsAdvancedFogEnabled(void) const;
  void EnableAdvancedFog(void);
  void DisableAdvancedFog(void);

  const psyqo::Color &GetAmbientColour(void) const;
  void SetAmbientColour(psyqo::Color colour);

  const psyqo::Color &GetFogColour(void) const;
  void SetFogColour(psyqo::Color colour);

  eastl::span<PointLight> GetPointLights(void);
  bool CreatePointLight(const psyqo::Vec3 &pos, const psyqo::FixedPoint<> &radius, const psyqo::Color &colour,
                        PointLight **pointLightOut, bool advanced = false);
  bool DestroyPointLight(PointLight *&pointLight);
  void DestroyAllPointLights(void);
};

struct PointLight {
  psyqo::Vec3 pos;
  psyqo::FixedPoint<> radius;
  psyqo::Color colour;
  bool active;
  bool advanced;
};
```

`Renderer` also has `SetFogColour` and `IsSimpleFogEnabled`. Prefer `Renderer::Instance().SetFogColour` over `Lighting::instance().SetFogColour`; see [Changing the fog colour](#changing-the-fog-colour) for why.

:::note[Renamed]
`SetAmbient` was renamed to `SetAmbientColour`, and `m_ambient`/`m_fogColour`/`m_isSimpleFogEnabled` are now private. Use the getters above instead of reaching for the fields directly.
:::

## Fog

Fog blends geometry toward the fog colour the further it is from the camera. Because the screen is also cleared to the fog colour, distant geometry fades into the background rather than ending at a hard edge.

There are two modes, and both are off by default:

|                           | Simple fog                                       | Advanced fog                                                       |
| ------------------------- | ------------------------------------------------ | ------------------------------------------------------------------ |
| Textured faces            | Tinted toward the fog colour, never fully faded  | Fade all the way into the fog colour                               |
| Good for                  | Dark fog colours, keeping the draw cost down     | Light fog colours, heavily textured scenes                         |
| Extra GPU commands        | None                                             | One more per partly fogged textured face, more for textures with holes |
| Where it starts           | Further from the camera                          | Closer to the camera                                               |
| Needs from your textures  | Nothing                                          | The STP bit, which `LoadTIM` sets by default                       |

If both are turned on, advanced fog wins and simple fog does nothing.

### Turning fog on

`StartScene()` looks at which mode is on and writes that mode's fog distances to the GTE, and `Process()` writes them again whenever the mode changes, so a mode can be turned on at any point. The usual place is the top of your scene's `start()`.

```cpp
void GameplayScene::start(StartReason reason) {
  Lighting::instance().EnableAdvancedFog();
  Renderer::Instance().SetFogColour({20, 20, 30});
  Renderer::Instance().StartScene();
  // ...
}
```

Or from game code, before the scene starts:

```cpp
Lighting::instance().EnableSimpleFog();
Renderer::Instance().SetFogColour({20, 20, 30});
g_madnightEngine.SwitchScene(&gameplayScene); // gameplayScene's start() calls StartScene()
```

Things to know:

- The on/off state is checked every frame, so enabling, disabling or switching fog mode takes effect straight away, with that mode's own fog distances, including after `StartScene()`.
- The fog distances are fixed per mode. `Renderer::SetFogNearFar` is private, so a game can't move them. Advanced fog starts closer to the camera and reaches full fog sooner than simple fog.
### Changing the fog colour

Use `Renderer::Instance().SetFogColour`. It stores the colour on `Lighting` and also writes it into the GTE, which is where simple fog reads it from. You can call it at any time, including mid-scene.

`Lighting::instance().SetFogColour` only stores the colour. The background and advanced fog pick it up on the next frame, but simple fog on meshes, billboards and 3D particles keeps using the old colour until the next `StartScene()`.

```cpp
// a storm rolling in: switch to a darker fog mid-scene
Renderer::Instance().SetFogColour({60, 60, 70});
```

### Simple fog

Simple fog blends each vertex colour toward the fog colour based on its depth, using the GTE. It runs after faces have been culled and clipped, so only faces that actually get drawn pay for it, and it adds no extra GPU commands.

On a textured face the vertex colour tints the texture rather than replacing it, so simple fog tints textured faces toward the fog colour without ever fully fading them out. Dark parts of a texture stay dark however far away they are. That suits a dark fog colour such as night-time black or deep blue, where the result looks like the scene fading into darkness. With a pale fog colour, textured faces won't fade into the background; use [advanced fog](#advanced-fog) for that.

```cpp
void GameplayScene::start(StartReason reason) {
  Lighting::instance().EnableSimpleFog();
  Renderer::Instance().SetFogColour({8, 8, 16}); // dark fog, where simple fog looks right
  Renderer::Instance().StartScene();
}
```

The cost is one GTE depth-cue operation per vertex of each drawn face.

### Advanced fog

Advanced fog (Silent Hill style) gives textured faces a real blend, `texel * (1 - t) + fog * t` where `t` is the fog amount at that vertex, so textured geometry fades fully into any fog colour, light or dark.

```cpp
void GameplayScene::start(StartReason reason) {
  Lighting::instance().EnableAdvancedFog();
  Renderer::Instance().SetFogColour({160, 160, 170}); // pale grey fog
  Renderer::Instance().StartScene();
}
```

How it draws, and what that means for you:

- A textured face with any fogged vertex is drawn twice: first an opaque untextured face in the fog colour scaled by `t`, then the textured face semi-transparent on top, with its vertex colours scaled by `(1 - t)`. Only texels with the STP bit set take part in the blend, which is why [`LoadTIM`](./textures.md) sets that bit unless the texture is loaded with flag 1.
- A face with no fogged vertices is drawn once, as normal.
- A face whose vertices are all fully fogged is skipped. The background shows through instead, and since `Render()` clears to the fog colour, it looks the same.
- An untextured face is always a single primitive, with its colour already blended as `vertex * (1 - t) + fog * t`.
- A texture with holes (transparent texels) has to be loaded with flag 1, so the fog is drawn on its texels and not over the holes. Each partly fogged face using it costs eight GPU commands, three of them polygons, instead of two. See [Textures](./textures.md) for how to load with flag 1, and the [SCENEBIN guide](../guides/scenebin.md#texture-extra-placement) for doing it from a manifest.

The extra commands come out of the same 130,000-byte per-frame arena as everything else, so a scene that fits without fog may not fit with it (see the bump allocator note under [Renderer](#renderer)). For detailed models, [quick advanced fog](#quick-advanced-fog) trades some accuracy for a much lower cost.

### Quick advanced fog

Setting the `RF_QUICK_ADVANCED_FOG` render flag on a `GameObject` swaps the second primitive per face for one primitive for the whole object. Each face is darkened by `(1 - t)`, then a single additive quad covering the object's screen rectangle adds the fog colour scaled by the object's average `t` across all its vertices. The flag does nothing unless advanced fog is on.

Use it for detailed models with lots of faces, such as characters, where drawing every face twice gets expensive. Because the whole object gets one fog amount, it suits compact objects; a long object stretching away from the camera gets the same fog along its whole length.

```cpp
// hero.tim must be loaded with flag 1 (see below)
GameObject *hero = g_madnightEngine.m_gameObjectManager.GetGameObjectByName("hero");
if (hero) {
  hero->SetRenderFlag(RF_QUICK_ADVANCED_FOG);
}
```

The quad only draws on pixels with the mask bit clear, so:

- the object's texture must be loaded with flag 1, or its texels come out with the mask bit set and get no fog;
- anything else inside that rectangle with the mask bit clear (the cleared background, other untextured or flag-1 geometry) gets the same add, which shows as a faint box around the object.

The cost is four extra GPU commands per object (the quad plus three state changes), however many faces it has.

### Fog on billboards and particles

Billboards and particles use one colour for all their corners. It's scaled by the ambient colour, then blended toward the fog colour using the depth of a single corner. That's a plain colour blend in both modes, without advanced fog's second primitive, so a textured billboard or particle is tinted toward the fog colour the way [simple fog](#simple-fog) tints textured faces.

Particles from a 2D emitter (`AreParticles2D()`) are drawn as sprites and take their fog amount from the CPU instead of the GTE: none up to the near fog distance, full at the far fog distance, and a straight line between the two. Those are the current fog mode's distances. With fog off they are drawn unfogged.

## Colour constants

`src/render/colour.hh`

```cpp
static constexpr psyqo::Color COLOUR_WHITE  = {.r = 255, .g = 255, .b = 255};
static constexpr psyqo::Color COLOUR_YELLOW = {.r = 255, .g = 255, .b = 0};
```

Used as UI defaults (e.g. `TextHUDElement`'s default colour, `MenuItem`'s default/selected text colour).

## Clipping

`src/render/clip.hh`

Free functions used by `RenderGameObjects`/`RenderBillboards`/`RenderParticles` to trivially reject screen-space primitives against the clip rectangle before they're pushed to the ordering table.

```cpp
// Returns non-zero if triangle (v0, v1, v2) is outside `clip`.
int tri_clip(const psyqo::Rect *clip, psyqo::Vertex *v0, psyqo::Vertex *v1, psyqo::Vertex *v2);

// Returns non-zero if quad (v0, v1, v2, v3) is outside `clip`.
int quad_clip(const psyqo::Rect *clip, psyqo::Vertex *v0, psyqo::Vertex *v1, psyqo::Vertex *v2, psyqo::Vertex *v3);
```

There is no near-plane or frustum clipping anywhere in this section: these are a trivial reject only, run after GTE projection, checking whether the already-projected 2D vertices fall entirely outside the screen rectangle on one side, and correctly rejecting the primitive when they do. Nothing here clips a polygon that straddles the screen edge or the near plane: it's a whole-primitive accept/reject test.
