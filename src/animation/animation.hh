/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "../quaternion.hh"
#include "EASTL/fixed_string.h"
#include "psyqo/vector.hh"
#include <cstdint>

// a file only takes the memory for what's in it, so these are here to catch broken files.
// keep them in sync with tools/blender_addon
static constexpr uint8_t MAX_ANIMATIONS = 32;
static constexpr uint8_t MAX_TRACKS = 15; // one for each bone
static constexpr uint8_t MAX_MARKERS = 5;
static constexpr uint8_t MAX_KEYS = 120;
static constexpr uint8_t MAX_ANIMATION_NAME_LENGTH = 32;
static constexpr uint8_t MAX_MARKER_NAME_LENGTH = 32;

enum KeyType : uint8_t { ROTATION, TRANSLATION };

// a rotation the way it is in the file, half the size of a `Quaternion`. turns into one when you use it
struct KeyRotation {
	int16_t w = 4096, x = 0, y = 0, z = 0;

	KeyRotation() = default;
	KeyRotation(const Quaternion& q) : w(q.w.value), x(q.x.value), y(q.y.value), z(q.z.value) {}

	operator Quaternion() const {
		Quaternion q;
		q.w.value = w;
		q.x.value = x;
		q.y.value = y;
		q.z.value = z;
		return q;
	}
};

// raw values of a `psyqo::Vec3`, up to 256.0_ws each way
struct KeyTranslation {
	int16_t x, y, z;
};

// what the frame should do. rotate or translate the bone/joint
struct Key {
	union {
		KeyRotation rotation = {};
		KeyTranslation translation;
	};

	uint16_t frame = 0;
	KeyType keyType = ROTATION; // 0 = quat, 1 = translation
};
static_assert(sizeof(Key) == 12);

// a track is basically "for this bone. do this"
struct Track {
	uint8_t type = 0;
	uint8_t jointId = 0;
	uint16_t numKeys = 0;
	Key* keys = nullptr;
};

// useful for marking a certain frame, can be used for say "play sound at this marker"
struct Marker {
	eastl::fixed_string<char, MAX_MARKER_NAME_LENGTH> name = "";
	uint16_t frame = 0;
};

// the actual animation
struct Animation {
	eastl::fixed_string<char, MAX_ANIMATION_NAME_LENGTH> name = "";
	uint32_t flags = 0;		   // bitfields. looped = 1
	uint16_t length = 0;	   // how many frames?
	uint16_t numTracks = 0;	   // how many tracks it contains
	uint16_t numMarkers = 0;   // number of markers
	Track* tracks = nullptr;   // the data in the tracks
	Marker* markers = nullptr; // the markers
};

// one animation file. its animations, tracks, keys and markers are all in the same block of memory
struct AnimationBin {
	AnimationBin* next = nullptr; // the file that was loaded before this one
	uint64_t nameHash = 0;
	bool keep = false; // stays when another file is loaded
	uint8_t numAnimations = 0;
	Animation* animations = nullptr;
};
