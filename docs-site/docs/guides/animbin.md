---
title: ANIMBIN Format
sidebar_position: 4
---

# ANIMBIN

Skeletal animation clips. Produced by `tools/blender_animbin.py`, parsed by
`AnimationManager::LoadAnimation`, played by `SkeletonController::PlayAnimation`.

Every multi-byte field is little-endian.

## Header

| Field | Type | Bytes | Notes |
|---|---|---|---|
| magic | char[7] | 7 | `ANIMBIN`, no terminator. Mismatch aborts the load. |
| version | uint8_t | 1 | Exporter writes 1. |
| numAnimations | uint8_t | 1 | |

## Animation record

Repeated `numAnimations` times.

| Field | Type | Bytes | Notes |
|---|---|---|---|
| name | char[32] | 32 | Fixed width, null-padded. |
| flags | uint32_t | 4 | Only bit 0 is read anywhere: set means looping. |
| length | uint16_t | 2 | Clip length in frames. See the time base section. |
| numTracks | uint16_t | 2 | |
| numMarkers | uint16_t | 2 | |

Then `numTracks` track records, then `numMarkers` marker records. Markers come after all
tracks, not interleaved.

### Track record

| Field | Type | Bytes | Notes |
|---|---|---|---|
| type | uint8_t | 1 | Parsed, stored, never read. Playback keys off each `Key.keyType` instead. |
| jointId | uint8_t | 1 | Index into the skeleton's bone array. |
| numKeys | uint16_t | 2 | |

### Key record

| Field | Type | Bytes | Notes |
|---|---|---|---|
| frame | uint16_t | 2 | Frame this key applies at. |
| keyType | uint8_t | 1 | 0 = ROTATION, 1 = TRANSLATION. Selects the payload below. |
| value (ROTATION) | int16_t x4 | 8 | Quaternion w, x, y, z in FP12 (x4096). |
| value (TRANSLATION) | int32_t x3 | 12 | Vector x, y, z, copied raw into a `psyqo::Vec3`. |

### Marker record

| Field | Type | Bytes |
|---|---|---|
| name | char[32] | 32 |
| frame | uint16_t | 2 |

## Time base

Frame numbers are **GPU vsync ticks**, not a fixed authoring rate and not milliseconds.
`Renderer::Process` computes `deltaTime` as the difference between successive
`GPU::getFrameCount()` values and `SkeletonController::PlayAnimation` adds that straight to
the current frame with no conversion.

The practical consequence: a clip advances one frame per refresh, so **the same file plays
about 20% faster on NTSC than on PAL**. Your Blender scene frame rate has no effect on
playback speed; it only decides how many keys get baked. If you need consistent timing
across regions you have to scale `deltaTime` by the refresh rate yourself.

## Interpolation

Rotation keys are interpolated with `Slerp`, which despite the name is a normalised linear
interpolation. Its own comment notes it is only correct for small rotations, which is fine
for adjacent keyframes and not fine for large steps. There is no blending between clips:
`SetAnimation` is an instant cut.

Non-looping clips clamp and hold on the last frame rather than stopping.

## Capacity limits

A file only takes the memory for what's in it, so these limits in `src/animation/animation.hh` are there to
catch broken files.

| Constant | Value | Bounds |
|---|---|---|
| `MAX_ANIMATIONS` | 32 | animations per file |
| `MAX_TRACKS` | 15 | tracks per animation |
| `MAX_KEYS` | 120 | keys per track |
| `MAX_MARKERS` | 5 | markers per animation |

`MAX_TRACKS` is the same as `MAX_BONES`, as every bone gets one track.

## Memory

A key is 12 bytes, and nearly everything a file takes is keys. An animation of 30 frames for 15 bones has
30 x 15 keys, which is about 5.4 KB. A track is another 8 bytes and an animation 72.

To save memory:

- **Use fewer keys.** The engine fills in what's between two keys. The [Blender add-on](overview.md#from-blender)
  puts one on every 2nd frame of an animation with more than 30 frames, and tells you how much memory they take.
- **Use fewer bones.** Every bone that deforms gets a track, even if it doesn't move.
- **Load only what the level needs.** Put what's in every level, such as the player, in a file of its own and
  [keep it loaded](../api/mesh-and-animation.md#keeping-a-file-loaded).

`blender_animbin.py` by itself puts a key on every frame. In `ALL` mode it only takes the first 30 frames of
each animation, and `ACTIVE` takes the frames you give it.

## Caveats

- **Translation keys are parsed and never applied.** The format defines them, the reader has
  a full branch for them, and `PlayAnimation` handles only `ROTATION` before its
  `// TODO: translation`. The exporter never emits one either: it bakes
  `channel_types={'ROTATION'}` and writes `keyType = 0` for every key. Animation is
  rotation-only in practice.
- **A translation key only has 2 bytes for each number in memory**, which is up to `256.0_ws` each way.
- **Markers are parsed and never emitted.** The exporter hardcodes `numMarkers` to 0 and has
  no marker-writing code.
- **`Track.type` and `version` are both dead.** Written, parsed, never consulted.

## Changelog

- **Version 1** (2025-10-11): initial format.
