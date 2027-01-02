/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#include "levelbin_loader.hh"
#include "../core/object/gameobject.hh"
#include "../madnight.hh"
#include "../render/lighting.hh"

#include <psyqo/fixed-point.hh>
#include <psyqo/vector.hh>

#include <EASTL/string_view.h>

struct LevelBinLod {
	uint32_t minDistance;
	eastl::string_view name;
	eastl::optional<psyqo::Color> colour;
};

psyqo::Coroutine<> LevelBinLoader::LoadLevel(const eastl::string_view& name) {
	auto buffer = co_await g_madnightEngine.m_archiveHelper.LoadFile(name);
	auto data = buffer.data();
	auto bufferSize = buffer.size();

	if (data == nullptr || bufferSize == 0) {
		printf("LEVELBIN: Failed to load level or it has no file size.\n");
		buffer.clear();
		co_return;
	}

	if (bufferSize < sizeof(LevelBinHeader)) {
		printf("LEVELBIN: File size is smaller than expected for this file, aborting load.\n");
		buffer.clear();
		co_return;
	}

	const uint8_t* ptr = data;

	LevelBin level = {};

	// header validation
	__builtin_memcpy(&level.header, data, sizeof(LevelBinHeader));
	if (eastl::string_view(level.header.magic, LEVELBIN_MAGIC.length()) != LEVELBIN_MAGIC) {
		printf("LEVELBIN: Invalid magic, aborting load.\n");
		buffer.clear();
		co_return;
	}

	if (level.header.version != 1) {
		printf("LEVELBIN: Invalid version, aborting load.\n");
		buffer.clear();
		co_return;
	}

	if (level.header.count == 0) {
		printf("LEVELBIN: No objects to load, aborting load.\n");
		buffer.clear();
		co_return;
	}

	ptr += sizeof(LevelBinHeader);

	// point lights are left lingering after a hard load and if we're loading a new level we should probably ditch them
	auto& lightingInstance = Lighting::instance();
	lightingInstance.DestroyAllPointLights();

	// header verified, now we can load the rest of the file
	uint16_t loadedCount = 0;
	for (auto i = 0; i < level.header.count; i++) {
		// the type and size come first, with some unused padding in-between
		auto type = static_cast<LevelBinType>(*ptr++);

		// unused padding
		ptr += sizeof(uint8_t);

		// size of this entry
		auto size = 0;
		__builtin_memcpy(&size, ptr, sizeof(uint16_t));
		ptr += sizeof(uint16_t);

		auto next = ptr + size;

		switch (type) {
		case LevelBinType::GAME_OBJECT: {
			// position
			psyqo::Vec3 pos = {};
			for (auto i = 0; i < 3; i++) {
				__builtin_memcpy(&pos[i].value, ptr, sizeof(int32_t));
				ptr += sizeof(int32_t);
			}

			// rotation
			GameObjectRotation rotation = {};
			int16_t tempVal = 0;

			__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
			rotation.x.value = tempVal;
			ptr += sizeof(int16_t);

			__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
			rotation.y.value = tempVal;
			ptr += sizeof(int16_t);

			__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
			rotation.z.value = tempVal;
			ptr += sizeof(int16_t);

			// render flags
			uint16_t renderFlags = 0;
			__builtin_memcpy(&renderFlags, ptr, sizeof(uint16_t));
			ptr += sizeof(uint16_t);

			// game object tag
			GameObjectTag tag = static_cast<GameObjectTag>(*ptr++);

			// box type
			uint8_t boxType = *ptr++;

			// box size
			psyqo::Vec3 boxSize = {};
			for (auto i = 0; i < 3; i++) {
				__builtin_memcpy(&boxSize[i].value, ptr, sizeof(int32_t));
				ptr += sizeof(int32_t);
			}

			// lod count (loaded later)
			uint8_t lodCount = *ptr++;

			// game object name
			uint8_t nameLen = *ptr++;

			eastl::string_view objectName(reinterpret_cast<const char*>(ptr), nameLen);
			ptr += nameLen;

			// mesh name
			nameLen = *ptr++;

			eastl::string_view meshName(reinterpret_cast<const char*>(ptr), nameLen);
			ptr += nameLen;

			// texture name
			nameLen = *ptr++;

			eastl::string_view textureName(reinterpret_cast<const char*>(ptr), nameLen);
			ptr += nameLen;

			// LODs
			LevelBinLod lods[MAX_LOD_COUNT] = {};
			if (lodCount > MAX_LOD_COUNT) {
				lodCount = 0;
			}

			if (lodCount > 0) {
				for (auto i = 0; i < lodCount; i++) {
					// min distance before lod appears
					__builtin_memcpy(&lods[i].minDistance, ptr, sizeof(int32_t));
					ptr += sizeof(int32_t);

					// name of the meshbin this lod will use
					nameLen = *ptr++;

					eastl::string_view lodMeshName(reinterpret_cast<const char*>(ptr), nameLen);
					ptr += nameLen;

					lods[i].name = lodMeshName;
				}

				// then a colour for each of them, which older files don't have
				for (auto i = 0; i < lodCount && ptr + sizeof(psyqo::Color) <= next; i++) {
					psyqo::Color colour;
					__builtin_memcpy(&colour.packed, ptr, sizeof(psyqo::Color));
					ptr += sizeof(psyqo::Color);

					if (colour.user) { // 1 if it has one
						lods[i].colour = colour;
					}
				}
			}

			// now we have everything we need to create the game object
			auto* object = g_madnightEngine.m_gameObjectManager.CreateGameObject(objectName, pos, rotation, tag);
			if (object != nullptr) {
				object->SetMesh(meshName);
				object->SetTexture(textureName);

				for (auto i = 0; i < lodCount; i++) {
					object->SetLOD(lods[i].name, psyqo::FixedPoint<>(lods[i].minDistance, psyqo::FixedPoint<>::RAW),
								   lods[i].colour);
				}

				if (renderFlags & (1 << RF_DISTANCE_CHECK)) {
					object->SetRenderFlag(RF_DISTANCE_CHECK);
				}
				if (renderFlags & (1 << RF_QUICK_ADVANCED_FOG)) {
					object->SetRenderFlag(RF_QUICK_ADVANCED_FOG);
				}

				if (boxType == 1) { // trigger
					object->SetAsTrigger(boxSize);
				} else if (boxType == 2) {
					object->SetCollisionBox(boxSize);
				}

				loadedCount++;
			} else {
				printf("LEVELBIN: WARNING!! GAME OBJECT LIMIT EXCEEDED, OBJECT %.*s SKIPPED.\n",
					   int(objectName.length()), objectName.data());
			}
			break;
		};

		case LevelBinType::POINT_LIGHT: {
			// position
			psyqo::Vec3 pos = {};
			for (auto i = 0; i < 3; i++) {
				__builtin_memcpy(&pos[i].value, ptr, sizeof(int32_t));
				ptr += sizeof(int32_t);
			}

			// radius
			int32_t radius = 0;
			__builtin_memcpy(&radius, ptr, sizeof(int32_t));
			ptr += sizeof(int32_t);

			// colour
			psyqo::Color colour = {0, 0, 0};
			colour.r = *ptr++;
			colour.g = *ptr++;
			colour.b = *ptr++;

			// is it an advanced one that will light all faces
			bool isAdvanced = *ptr++;

			// name (for use later on)
			uint8_t nameLen = *ptr++;

			eastl::string_view lightName(reinterpret_cast<const char*>(ptr), nameLen);
			ptr += nameLen;

			if (lightingInstance.CreatePointLight(pos, psyqo::FixedPoint<>(radius, psyqo::FixedPoint<>::RAW), colour,
												  nullptr, isAdvanced)) {
				loadedCount++;
			} else {
				printf("LEVELBIN: WARNING!! POINT LIGHT LIMIT "
					   "EXCEEDED, LIGHT %.*s SKIPPED.\n",
					   int(lightName.length()), lightName.data());
			}
			break;
		}

		default: { // anything unknown, including emitters for now
			break;
		}
		}

		ptr = next;
	}

	buffer.clear();
	printf("LEVELBIN: Successfully loaded %d level objects.\n", loadedCount);
};
