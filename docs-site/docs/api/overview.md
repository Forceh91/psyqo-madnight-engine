---
title: API Reference
sidebar_position: 1
---

# API Reference

This section documents the engine's public classes and functions, organized by subsystem. It's written from the engine source directly — where a class's intent isn't obvious from its name, the description below explains what it's for and how it's meant to be used.

As of v0.0.1, the engine's managers (`GameObjectManager`, `MeshManager`, `TextureManager`, `ColbinManager`, `SoundManager`, `ModSoundManager`, `AnimationManager`, `BillboardManager`, `ParticleEmitterManager`, `FileLoader`, `ArchiveHelper`, `ControllerHelper`, `Collision`, `Raycast`, `SkeletonController`, `DebugMenu`, `PerfMonitor`, and `FontManager`) are **non-static instance members owned by `MadnightEngine`**, not static classes — call them off the global engine instance, e.g. `g_madnightEngine.m_gameObjectManager.CreateGameObject(...)` rather than `GameObjectManager::CreateGameObject(...)`. See [Updating the Engine → v0.0.1](../getting-started/updating-the-engine.md#v001-instance-based-managers) for the full list of member names.

A couple of things remain classic singletons reached via `Instance()`/`instance()` — `Renderer` and `Lighting` — and a handful of types (`GameObject`, `Camera`, `Billboard`, `ParticleEmitter`, `Menu`, HUD elements) are regular value/instance types you create and own yourself, usually via a manager's `Create*` call. Several of those (`GameObject`, `Billboard`, `Particle`, `ParticleEmitter`) now have **private constructors with their owning manager as a `friend`**, so they can only be constructed through that manager's `Create*` call, not directly in game code.

- [Core](./core.md): [`GameObject`](./core.md#gameobject), [`GameObjectManager`](./core.md#gameobjectmanager), [billboards](./core.md#billboard), [particles](./core.md#particleemitter), [debug tooling](./core.md#debugmenu)
- [Render](./render.md): [`Camera`](./render.md#camera), [`Renderer`](./render.md#renderer), [lighting](./render.md#lighting), [fog](./render.md#fog), [colour constants](./render.md#colour-constants), [clipping](./render.md#clipping)
- [Mesh & Animation](./mesh-and-animation.md): [`MeshManager`](./mesh-and-animation.md#meshmanager), [skeletons](./mesh-and-animation.md#skeleton--skeletoncontroller), [`AnimationManager`](./mesh-and-animation.md#animationmanager), [`Quaternion`](./mesh-and-animation.md#quaternion)
- [Physics & Collision](./physics-and-collision.md): [`Collision`](./physics-and-collision.md#collision), [`Raycast`](./physics-and-collision.md#raycast), [`ColbinManager`](./physics-and-collision.md#colbinmanager)
- [Controller](./controller.md): analog sticks, analog mode and deadzones
- [Math](./math.md): [vectors](./math.md#vector), [lerp](./math.md#lerp), [trig](./math.md#trig), [matrices](./math.md#matrix), [random numbers](./math.md#rand)
- [Sound](./sound.md): [`SoundManager`](./sound.md#soundmanager) for VAG sound effects, [`ModSoundManager`](./sound.md#modsoundmanager) for MOD music
- [Textures](./textures.md): [loading](./textures.md#loading-a-texture), [VRAM placement](./textures.md#placing-textures-in-vram), [transparency](./textures.md#transparency-and-the-stp-bit)
- [UI](./ui.md): [`GameplayHUD`](./ui.md#gameplayhud), HUD elements, [`Menu`](./ui.md#menu)
- [Fonts & Text](./fonts.md): [printing text](./fonts.md#printing-text), [alignment](./fonts.md#alignment), [word wrap](./fonts.md#word-wrap), [loading a font](./fonts.md#loading-your-own-font)
- [Helpers](./helpers.md): [world-space literals](./helpers.md#world-space-literals), [`LoadQueue`](./helpers.md#loadqueue), [loading screens](./helpers.md#loading-screens), [`ArchiveHelper`](./helpers.md#archivehelper)
- [Memory Card](./memory-card.md): [checking for a card](./memory-card.md#checking-for-a-card), [writing](./memory-card.md#writing-a-save) and [reading](./memory-card.md#reading-a-save) saves

:::note[Source of truth]
These pages are written from the engine source. If something here disagrees with the code, the code is right, and a PR or an issue fixing the page is welcome.
:::
