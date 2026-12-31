/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "animation_manager.hh"
#include "../helpers/archive.hh"
#include "../madnight.hh"
#include "animation.hh"
#include <EASTL/fixed_string.h>
#include <psyqo/alloc.h>
#include <psyqo/xprintf.h>

namespace {
// reads the file from front to back. going past the end gives zeroes and clears `ok`
struct Reader {
	const uint8_t* ptr;
	const uint8_t* end;
	bool ok = true;

	const uint8_t* Skip(size_t size) {
		if (size > size_t(end - ptr)) {
			ok = false;
			ptr = end;
			return nullptr;
		}
		auto* start = ptr;
		ptr += size;
		return start;
	}

	template <typename T> T Read(void) {
		T value = 0;
		if (auto* from = Skip(sizeof(T))) {
			__builtin_memcpy(&value, from, sizeof(T));
		}
		return value;
	}

	// the names are padded with zeroes, but one that uses all of its bytes has none at the end
	template <typename S> void ReadName(S& name, size_t size) {
		if (auto* from = reinterpret_cast<const char*>(Skip(size))) {
			size_t length = 0;
			while (length < size && from[length] != 0) {
				length++;
			}
			name.assign(from, length);
		}
	}
};

// hands out the parts of the block of memory for a file, or only adds up their sizes when there's no block yet
struct Block {
	uint8_t* start = nullptr;
	size_t used = 0;

	template <typename T> T* Take(size_t count) {
		used = (used + alignof(T) - 1) & ~(alignof(T) - 1);
		auto* items = start ? reinterpret_cast<T*>(start + used) : nullptr;
		used += sizeof(T) * count;
		for (size_t i = 0; items && i < count; i++) {
			new (&items[i]) T();
		}
		return items;
	}
};

// this runs twice, first without any memory to find out how much is needed and if the file is alright, then to fill it
// in. what it counts on the way has to come from the file, `anim` and `track` only exist the second time
bool ReadFile(Reader reader, Block& block) {
	auto* bin = block.Take<AnimationBin>(1);

	auto* magic = reader.Skip(7);
	if (magic == nullptr || __builtin_memcmp(magic, "ANIMBIN", 7) != 0) {
		printf("ANIMATIONS: Header is invalid. aborting.\n");
		return false;
	}

	reader.Read<uint8_t>(); // version
	auto numAnimations = reader.Read<uint8_t>();
	if (numAnimations > MAX_ANIMATIONS) {
		printf("ANIMATIONS: File declares %d animations, max is %d, aborting load.\n", numAnimations, MAX_ANIMATIONS);
		return false;
	}

	auto* animations = block.Take<Animation>(numAnimations);
	if (bin) {
		bin->numAnimations = numAnimations;
		bin->animations = animations;
	}

	for (int32_t i = 0; i < numAnimations && reader.ok; i++) {
		Animation header;
		reader.ReadName(header.name, MAX_ANIMATION_NAME_LENGTH);
		header.flags = reader.Read<uint32_t>();
		header.length = reader.Read<uint16_t>();
		header.numTracks = reader.Read<uint16_t>();
		header.numMarkers = reader.Read<uint16_t>();

		if (header.numTracks > MAX_TRACKS) {
			printf("ANIMATIONS: Animation declares %d tracks, max is %d, aborting load.\n", header.numTracks,
				   MAX_TRACKS);
			return false;
		}
		if (header.numMarkers > MAX_MARKERS) {
			printf("ANIMATIONS: Animation declares %d markers, max is %d, aborting load.\n", header.numMarkers,
				   MAX_MARKERS);
			return false;
		}

		header.tracks = block.Take<Track>(header.numTracks);
		header.markers = block.Take<Marker>(header.numMarkers);

		// load the tracks (should be one per bone)
		for (int32_t j = 0; j < header.numTracks && reader.ok; j++) {
			Track track;
			track.type = reader.Read<uint8_t>();	// rotation or translation
			track.jointId = reader.Read<uint8_t>(); // which bone
			track.numKeys = reader.Read<uint16_t>();

			if (track.numKeys > MAX_KEYS) {
				printf("ANIMATIONS: Track declares %d keys, max is %d, aborting load.\n", track.numKeys, MAX_KEYS);
				return false;
			}

			track.keys = block.Take<Key>(track.numKeys);

			for (int32_t k = 0; k < track.numKeys && reader.ok; k++) {
				Key key;
				key.frame = reader.Read<uint16_t>();
				key.keyType = KeyType(reader.Read<uint8_t>());

				if (key.keyType == KeyType::ROTATION) {
					key.rotation.w = reader.Read<int16_t>();
					key.rotation.x = reader.Read<int16_t>();
					key.rotation.y = reader.Read<int16_t>();
					key.rotation.z = reader.Read<int16_t>();
				} else if (key.keyType == KeyType::TRANSLATION) {
					key.translation.x = reader.Read<int32_t>();
					key.translation.y = reader.Read<int32_t>();
					key.translation.z = reader.Read<int32_t>();
				}

				if (track.keys) {
					track.keys[k] = key;
				}
			}

			if (header.tracks) {
				header.tracks[j] = track;
			}
		}

		for (int32_t j = 0; j < header.numMarkers && reader.ok; j++) {
			Marker marker;
			reader.ReadName(marker.name, MAX_MARKER_NAME_LENGTH);
			marker.frame = reader.Read<uint16_t>();
			if (header.markers) {
				header.markers[j] = marker;
			}
		}

		if (animations) {
			animations[i] = header;
		}
	}

	if (!reader.ok) {
		printf("ANIMATIONS: File is cut short, aborting load.\n");
		return false;
	}

	return true;
}
} // namespace

AnimationBin* ReadAnimationBin(const uint8_t* data, size_t size) {
	Reader reader{data, data + size};
	Block block;
	if (!ReadFile(reader, block)) {
		return nullptr;
	}

	auto needed = block.used;
	block = {static_cast<uint8_t*>(psyqo_malloc(needed)), 0};
	if (block.start == nullptr) {
		printf("ANIMATIONS: Not enough memory, %d bytes needed.\n", int(needed));
		return nullptr;
	}

	ReadFile(reader, block);
	return reinterpret_cast<AnimationBin*>(block.start);
}

psyqo::Coroutine<> AnimationManager::LoadAnimation(const eastl::string_view& animationsFile, bool keep) {
	auto nameHash = HashName(animationsFile);
	if (auto* loaded = FindFile(nameHash)) {
		// already in memory. a file that's kept stays that way, even if it's asked for without `keep` later
		if (keep) {
			loaded->keep = true;
		}
		co_return;
	}

	auto buffer = co_await g_madnightEngine.m_archiveHelper.LoadFile(animationsFile);
	if (buffer.data() == nullptr || buffer.size() == 0) {
		buffer.clear();
		printf("ANIMATIONS: Failed to load animations file or it has no file size.\n");
		co_return;
	}

	// before reading the new one, so there's never memory needed for both
	if (!keep) {
		UnloadReplaceable();
	}

	auto size = buffer.size();
	auto* bin = ReadAnimationBin(buffer.data(), size);
	buffer.clear();
	if (bin == nullptr) {
		co_return;
	}

	bin->nameHash = nameHash;
	bin->keep = keep;
	bin->next = m_loaded;
	m_loaded = bin;
	printf("ANIMATIONS: Successfully loaded animations file of %d bytes into memory.\n", int(size));
}

void AnimationManager::UnloadAnimation(const eastl::string_view& animationsFile) {
	if (auto* bin = FindFile(HashName(animationsFile))) {
		Unload(bin);
	}
}

void AnimationManager::UnloadReplaceable(void) {
	for (auto* bin = m_loaded; bin != nullptr;) {
		auto* next = bin->next;
		if (!bin->keep) {
			Unload(bin);
		}
		bin = next;
	}
}

void AnimationManager::Unload(AnimationBin* bin) {
	// nothing can keep playing what's about to be gone
	auto stop = [bin](Skeleton* skeleton) {
		if (skeleton != nullptr && skeleton->animation >= bin->animations &&
			skeleton->animation < bin->animations + bin->numAnimations) {
			g_madnightEngine.m_skeletonController.ClearAnimation(skeleton);
		}
	};
	for (auto* object : g_madnightEngine.m_gameObjectManager.GetActiveGameObjects()) {
		stop(object->activeSkeleton());
	}
	for (int32_t i = 0; i < MAX_LOADED_MESHES; i++) {
		stop(g_madnightEngine.m_meshManager.GetMeshes()[i].mesh.skeleton);
	}

	for (auto** link = &m_loaded; *link != nullptr; link = &(*link)->next) {
		if (*link == bin) {
			*link = bin->next;
			break;
		}
	}
	psyqo_free(bin);
}

AnimationBin* AnimationManager::FindFile(uint64_t nameHash) {
	for (auto* bin = m_loaded; bin != nullptr; bin = bin->next) {
		if (bin->nameHash == nameHash) {
			return bin;
		}
	}

	return nullptr;
}

Animation*
AnimationManager::GetAnimationFromName(const eastl::fixed_string<char, MAX_ANIMATION_NAME_LENGTH>& animationName) {
	for (auto* bin = m_loaded; bin != nullptr; bin = bin->next) {
		for (int32_t i = 0; i < bin->numAnimations; i++) {
			if (bin->animations[i].name == animationName) {
				return &bin->animations[i];
			}
		}
	}

	return nullptr;
}
