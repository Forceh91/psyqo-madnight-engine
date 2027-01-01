---
title: Madnight Engine
slug: /
sidebar_position: 1
---

# Madnight Engine

:::info[AI Disclaimer]

AI usage in this repository has been limited to tooling, documentation generation, and unit testing. AI was **not** used to author any engine code. However, AI assistance was used to refactor existing logic and implement fixes for minor bugs and logic issues. All AI-generated changes went through the issue tracker and were reviewed and approved before being merged, and were submitted under @RixNobis.

:::

Madnight Engine is a reusable engine layer for PlayStation 1 homebrew, built on top of the [psyqo](https://github.com/grumpycoders/pcsx-redux/tree/main/src/mips/psyqo) / [nugget](https://github.com/pcsx-redux/nugget) framework. It's the engine behind Madnight Games' PS1 projects, open-sourced so anyone can build a game on top of it.

:::caution[Early days]

This engine is in an **ALPHA state**, however it is at the point where you should be able to at least get some form of 3D game working with it. My unreleased tech demo of [Supermarket Sweep](https://discord.com/channels/642647820683444236/1485343661439848508) runs off of it. Pull requests with fixes and improvements are very welcome.

:::

## What it gives you

- **Object & scene management** — [`GameObject`](./api/core.md#gameobject) / [`GameObjectManager`](./api/core.md#gameobjectmanager), plus a [`Camera`](./api/render.md#camera) with fixed, follow, and free-look modes
- **Rendering** — an ordering-table-based [`Renderer`](./api/render.md#renderer) with GTE-accelerated fog, ambient lighting, textured/Gouraud quads, and automatic subdivision of large polys
- **Collision & physics primitives** — AABB and SAT (OBB) collision tests, raycasting against tagged game objects, and CD-baked collision meshes (`.COLBIN`)
- **Skeletal animation** — quaternion-based skeletons and bone tracks (`.ANIMBIN`) driven by [`SkeletonController`](./api/mesh-and-animation.md#skeleton--skeletoncontroller)
- **Particles & billboards** — a lightweight [`ParticleEmitter`](./api/core.md#particleemitter)/[`Billboard`](./api/core.md#billboard) system for sprite-based effects
- **UI** — a [`GameplayHUD`](./api/ui.md#gameplayhud) for on-screen text/sprites, and a [`Menu`](./api/ui.md#menu) scene base class for interactive menus with configurable pad bindings
- **Text** — proportional [fonts](./api/fonts.md) baked from a TTF or a hand-drawn PNG, with alignment, word wrap and text placed in the 3D world
- **Audio** — SPU-backed VAG sample playback via [`SoundManager`](./api/sound.md#soundmanager), and MOD tracker music via [`ModSoundManager`](./api/sound.md#modsoundmanager)
- **Asset loading** — CD-ROM archive loading via [`ArchiveHelper`](./api/helpers.md#archivehelper) (`CDRomHelper` is deprecated), texture and mesh managers, all built around `psyqo::Coroutine`
- **Debug tooling** — an in-game debug menu and a performance monitor HUD (FPS, heap usage, rendered object counts)

## Where to go next

- New to the engine? Start with [Getting Started](./getting-started/overview.md).
- Working with Blender-exported assets? See the [Asset Pipeline Guides](./guides/overview.md).
- Looking up a class or function? Jump to the [API Reference](./api/overview.md).

## Credits

Huge thanks to the [PSX.Dev Discord](https://discord.gg/QByKPpH) and [Nicolas Noble](https://github.com/nicolasnoble) for their help getting this engine off the ground and for all things psyqo / PS1 hardware.
