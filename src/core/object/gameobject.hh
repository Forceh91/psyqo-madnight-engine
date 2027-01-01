/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#pragma once

#include "../../mesh/mesh_manager.hh"
#include "../../render/lights/vertex_lighting.hh"
#include "../../textures/texture_manager.hh"
#include "../collision_types.hh"
#include "gameobject_defs.hh"

#include <psyqo/fixed-point.hh>
#include <psyqo/trigonometry.hh>
#include <psyqo/vector.hh>

#include <EASTL/array.h>
#include <EASTL/optional.h>

static constexpr uint8_t MAX_GAMEOBJECT_NAME_LENGTH = 32;

enum GameObjectQuadType {
	Quad,
	TexturedQuad,
	GouraudQuad,
	GouraudTextureQuad,
};

typedef struct _GAMEOBJECT_ROTATION {
	psyqo::Angle x = 0, y = 0, z = 0;
} GameObjectRotation;

enum RenderFlags {
	RF_NONE = 0,
	RF_DISTANCE_CHECK = 1,
	RF_QUICK_ADVANCED_FOG = 2 /* when advanced fog is turned on this just masks the model with a semi transparent quad
								 rather than drawing it twice (useful for detailed characters)*/
};

struct GameObjectLOD {
	MeshBin* mesh = nullptr;
	psyqo::FixedPoint<> minDistance = 0;
	psyqo::Color colour = {.packed = 0}; // `user` is 1 if it's drawn in this colour, and 0 if it uses the texture
};

static constexpr uint8_t MAX_LOD_COUNT = 2; // not including the main mesh, so gives you three levels

class GameObject final {
	friend class GameObjectManager;
	template <class T, int16_t N> friend class Pool;

	uint64_t m_nameHash = 0;
	eastl::fixed_string<char, MAX_GAMEOBJECT_NAME_LENGTH> m_name = "";
	// these two share 4 bytes. apart, each gets 2 bytes of padding, and there are always 500 game objects in the pool
	int16_t m_id = INVALID_POOL_ID;
	uint16_t m_renderFlags = 0;
	GameObjectQuadType m_quadType = GameObjectQuadType::Quad;
	GameObjectTag m_tag = GameObjectTag::NONE;
	int8_t m_currentLOD = -1; // index into `m_lods` of what was drawn last, -1 is the main mesh
	psyqo::Vec3 m_pos = {0, 0, 0};
	GameObjectRotation m_rotation = {0, 0, 0};
	psyqo::Matrix33 m_rotationMatrix = {0};
	MeshBin* m_mesh = nullptr;
	Skeleton* m_skeleton = nullptr; // its own copy, see `skeleton`
	TimFile* m_texture = nullptr;
	VertexLighting* m_vertexLighting = nullptr; // only once an advanced point light reaches it

	// cheapest way to store lod info for 500 game objects
	eastl::array<GameObjectLOD, MAX_LOD_COUNT> m_lods = {};

	OBB m_obb = {0};
	CollisionType m_collisionType = CollisionType::SOLID;
	uint32_t m_flags = 0;

	void GenerateRotationMatrix(void);
	void GenerateOBB(void);
	void UpdateOBB(void);
	void FreeSkeleton(void);
	void FreeVertexLighting(void);

	void Init(const eastl::string_view& name, const uint64_t& nameHash, const psyqo::Vec3& pos,
			  const GameObjectRotation& rotation, const GameObjectTag& tag, const int16_t& id) {
		m_nameHash = nameHash;
		m_name.assign(name.data(), name.length());
		m_pos = pos;
		m_rotation = rotation;
		m_tag = tag;
		m_id = id;
		m_flags = 0;
		m_renderFlags = 0;

		GenerateRotationMatrix();
	};
	void Destroy(void);

	GameObject() = default;

  public:
	constexpr uint64_t nameHash() { return m_nameHash; }
	const constexpr eastl::fixed_string<char, MAX_GAMEOBJECT_NAME_LENGTH>& name() const { return m_name; }
	const constexpr int16_t& id() const { return m_id; };
	const constexpr psyqo::Vec3& pos() const { return m_pos; }

	const constexpr psyqo::Vec3* posPtr() const { return &m_pos; }
	constexpr psyqo::Vec3* posPtr() { return &m_pos; }

	const constexpr GameObjectRotation& rotation() const { return m_rotation; }
	const constexpr psyqo::Matrix33& rotationMatrix() const { return m_rotationMatrix; }
	const constexpr MeshBin* mesh() const { return m_mesh; }
	const constexpr TimFile* texture() const { return m_texture; }

	// this object's own copy of the mesh's skeleton, so it can play its own animation. the copy is made the first time
	// you call this and freed by `SetMesh` or when the object is destroyed. until then the object uses the mesh's
	// skeleton, which it shares with every other object that has no copy. `nullptr` if the mesh has no skeleton
	Skeleton* skeleton(void);

	// used by the renderer to keep the light of advanced point lights
	VertexLighting*& vertexLighting(void) { return m_vertexLighting; }

	// the skeleton this object is drawn with, never makes a copy
	Skeleton* activeSkeleton(void) const { return m_skeleton ? m_skeleton : (m_mesh ? m_mesh->skeleton : nullptr); }

	const constexpr GameObjectTag& tag() const { return m_tag; }
	const constexpr GameObjectQuadType& quadType() const { return m_quadType; }
	const constexpr OBB& obb() const { return m_obb; }

	void SetPosition(const psyqo::Vec3& pos);
	void SetPosition(psyqo::FixedPoint<12> x, psyqo::FixedPoint<12> y, psyqo::FixedPoint<12> z);
	void SetRotation(const GameObjectRotation& rotation);
	void SetRotation(psyqo::Angle x, psyqo::Angle y, psyqo::Angle z);
	void SetMesh(const eastl::string_view& meshName);
	void SetTexture(const eastl::string_view& textureName);
	// call this after calling `SetMesh` as it will clear out the LODs
	// a LOD uses the same texture as the main mesh, with its own UVs. you should use this for scenery rather than the
	// player, you dont want to have three different details that. (far away) scenery objects will benefit more
	// anything that contains a skeleton will always pose the main mesh, not the lod mesh.
	// with a `colour` it's drawn in that one colour and without the texture, which is a lot faster. lights and fog
	// still work, but every face gets one shade
	bool SetLOD(const eastl::string_view& meshName, const psyqo::FixedPoint<>& minDistance,
				const eastl::optional<psyqo::Color>& colour = eastl::nullopt);

	// used by the renderer to determine the best meshbin to use
	MeshBin* BestLOD(const psyqo::FixedPoint<>& distance);
	// the colour of what `BestLOD` picked last, `nullptr` if that uses the texture
	const psyqo::Color* lodColour(void) const {
		return m_currentLOD >= 0 && m_lods[m_currentLOD].colour.user ? &m_lods[m_currentLOD].colour : nullptr;
	}

	// note: doesn't actually do anything yet. need to figure it out later when its important
	void SetQuadType(const GameObjectQuadType quadType) { m_quadType = quadType; }
	void SetAsTrigger(const psyqo::Vec3& size);

	// allows you to set a collision box on an object without changing its type into a trigger.
	// any `SetMesh` call will overwrite this so always call it AFTER setting the mesh if you wish to do an override.
	// on a `SOLID` (default) object with a mesh, the collision box is centred via the mesh. without a mesh it's centred
	// on its pos
	void SetCollisionBox(const psyqo::Vec3& size);

	bool HasRenderFlag(const RenderFlags& rf) { return m_renderFlags & (1 << rf); }
	void SetRenderFlag(const RenderFlags& rf) { m_renderFlags |= (1 << rf); }
	void ClearRenderFlag(const RenderFlags& rf) { m_renderFlags &= ~(1 << rf); }
	void ClearRenderFlags(void) { m_renderFlags = RF_NONE; }

	bool HasFlag(const uint32_t& rf) { return m_flags & (1 << rf); }
	void SetFlag(const uint32_t& rf) { m_flags |= (1 << rf); }
	void ClearFlag(const uint32_t& rf) { m_flags &= ~(1 << rf); }
	void ClearFlags(void) { m_flags = 0; }
};
