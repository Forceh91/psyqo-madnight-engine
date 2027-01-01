/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "gameobject.hh"

#include "../../madnight.hh"

#include <psyqo/fixed-point.hh>
#include <psyqo/gte-math.hh>
#include <psyqo/soft-math.hh>

#include <EASTL/sort.h>

using namespace psyqo::fixed_point_literals;

void GameObject::Destroy(void) {
	m_nameHash = 0;
	m_name.clear();
	m_pos = {0, 0, 0};
	m_rotation = {0, 0, 0};
	m_tag = GameObjectTag::NONE;
	FreeSkeleton();
	FreeVertexLighting();
	m_mesh = nullptr;
	m_texture = nullptr;
	m_rotationMatrix = {0};
	m_obb = {{0, 0, 0}, {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}}, {0, 0, 0}, 0};
	m_collisionType = CollisionType::SOLID;
	m_id = INVALID_POOL_ID;
	m_flags = 0;
	m_renderFlags = 0;
	m_quadType = GameObjectQuadType::Quad;
	m_lods = {};
	m_currentLOD = -1;
}

void GameObject::SetMesh(const eastl::string_view& meshName) {
	m_lods = {};
	m_currentLOD = -1;

	FreeSkeleton();
	FreeVertexLighting();
	g_madnightEngine.m_meshManager.GetMeshFromName(meshName, &m_mesh);
	GenerateOBB();
}

Skeleton* GameObject::skeleton(void) {
	if (m_skeleton == nullptr && m_mesh != nullptr) {
		m_skeleton = CopySkeleton(m_mesh->skeleton);
	}

	return m_skeleton;
}

void GameObject::FreeSkeleton(void) {
	psyqo_free(m_skeleton);
	m_skeleton = nullptr;
}

void GameObject::FreeVertexLighting(void) {
	psyqo_free(m_vertexLighting);
	m_vertexLighting = nullptr;
}

void GameObject::SetTexture(const eastl::string_view& textureName) {
	g_madnightEngine.m_textureManager.GetTextureFromName(textureName, &m_texture);
}

bool GameObject::SetLOD(const eastl::string_view& meshName, const psyqo::FixedPoint<>& minDistance,
						const eastl::optional<psyqo::Color>& colour) {
	int freeIx = -1;
	for (int i = 0; i < MAX_LOD_COUNT; i++) {
		if (m_lods[i].mesh == nullptr) {
			freeIx = i;
			break;
		}
	}

	if (freeIx == -1) {
		return false;
	}

	// try and load the mesh from the name
	MeshBin* lodMeshBin = nullptr;
	g_madnightEngine.m_meshManager.GetMeshFromName(meshName, &lodMeshBin);
	if (lodMeshBin == nullptr) {
		return false;
	}

	// store that into the lod slot
	m_lods[freeIx] = {lodMeshBin, minDistance};
	if (colour) {
		m_lods[freeIx].colour = {{.r = colour->r, .g = colour->g, .b = colour->b, .user = 1}};
	}

	// sort by distance, farthest first, for quicker selection later
	eastl::sort(m_lods.begin(), m_lods.end(),
				[](const GameObjectLOD& a, const GameObjectLOD& b) { return a.minDistance > b.minDistance; });
	m_currentLOD = -1; // they could've moved

	return true;
}

MeshBin* GameObject::BestLOD(const psyqo::FixedPoint<>& distance) {
	// this should be sorted by distance so the first one less than the distance asked for is the best pick
	for (int i = 0; i < MAX_LOD_COUNT; i++) {
		const auto& lod = m_lods[i];
		// break when we see an empty mesh so the object doesn't disappear
		if (lod.mesh == nullptr) {
			break;
		}

		auto minDistance = m_currentLOD == i ? lod.minDistance - 0.5_ws : lod.minDistance;
		if (minDistance <= distance) {
			m_currentLOD = i;
			return lod.mesh;
		}
	}

	m_currentLOD = -1;

	// nothing found, fall back to the main mesh
	return m_mesh;
}

void GameObject::SetPosition(const psyqo::Vec3& pos) {
	m_pos = pos;
	UpdateOBB();
}

void GameObject::SetPosition(psyqo::FixedPoint<12> x, psyqo::FixedPoint<12> y, psyqo::FixedPoint<12> z) {
	m_pos.x = x;
	m_pos.y = y;
	m_pos.z = z;

	// update the OBB
	UpdateOBB();
}

void GameObject::SetRotation(const GameObjectRotation& rotation) {
	m_rotation = rotation;
	GenerateRotationMatrix();
}

void GameObject::SetRotation(psyqo::Angle x, psyqo::Angle y, psyqo::Angle z) {
	m_rotation.x = x;
	m_rotation.y = y;
	m_rotation.z = z;

	GenerateRotationMatrix();
}

void GameObject::SetAsTrigger(const psyqo::Vec3& triggerSize) {
	// mark as trigger
	m_collisionType = CollisionType::TRIGGER;

	// generate half extents from trigger size, this should never need to change
	m_obb.halfExtents = triggerSize / 2;

	// generate the obb axes
	UpdateOBB();
}

void GameObject::SetCollisionBox(const psyqo::Vec3& size) {
	// generate half extents from size, this should never need to change
	m_obb.halfExtents = size / 2;

	// generate the obb axes
	UpdateOBB();
}

void GameObject::GenerateRotationMatrix(void) {
	auto roll =
		psyqo::SoftMath::generateRotationMatrix33(m_rotation.x, psyqo::SoftMath::Axis::X, g_madnightEngine.m_trig);
	auto pitch =
		psyqo::SoftMath::generateRotationMatrix33(m_rotation.y, psyqo::SoftMath::Axis::Y, g_madnightEngine.m_trig);
	auto yaw =
		psyqo::SoftMath::generateRotationMatrix33(m_rotation.z, psyqo::SoftMath::Axis::Z, g_madnightEngine.m_trig);

	// create complete x/y/z rotation. this is done ROLL then YAW then PITCH
	psyqo::Matrix33 tempMatrix = {0};
	psyqo::GteMath::multiplyMatrix33(yaw, pitch, &tempMatrix);
	psyqo::GteMath::multiplyMatrix33(tempMatrix, roll, &m_rotationMatrix);

	// update the OBB
	UpdateOBB();
}

// the directions the box's own x, y and z point in once it is turned, which are the columns of the matrix
static void SetBoxAxes(const psyqo::Matrix33& rotation, OBB& obb) {
	obb.axes[0] = {rotation.vs[0].x, rotation.vs[1].x, rotation.vs[2].x};
	obb.axes[1] = {rotation.vs[0].y, rotation.vs[1].y, rotation.vs[2].y};
	obb.axes[2] = {rotation.vs[0].z, rotation.vs[1].z, rotation.vs[2].z};
}

void GameObject::GenerateOBB(void) {
	if (m_mesh == nullptr) {
		// printf("GAME OBJECT: [WARNING] You tried to generate an OBB before you had a mesh assigned.\n");
		return;
	}

	psyqo::Vec3 rotatedCentre = {0}, localCentre = (m_mesh->collisionBox.min + m_mesh->collisionBox.max) / 2;
	psyqo::GteMath::matrixVecMul3(m_rotationMatrix, localCentre, &rotatedCentre);

	m_obb.center = m_pos + rotatedCentre;
	m_obb.halfExtents = (m_mesh->collisionBox.max - m_mesh->collisionBox.min) / 2;

	SetBoxAxes(m_rotationMatrix, m_obb);
}

void GameObject::UpdateOBB(void) {
	psyqo::Vec3 rotatedCentre = {0, 0, 0}, localCentre = {0, 0, 0};
	if (m_collisionType == CollisionType::SOLID && m_mesh) {
		localCentre = (m_mesh->collisionBox.min + m_mesh->collisionBox.max) / 2;
	}

	psyqo::GteMath::matrixVecMul3(m_rotationMatrix, localCentre, &rotatedCentre);

	// update the centre
	m_obb.center = m_pos + rotatedCentre;

	// and the new rotation matrix
	SetBoxAxes(m_rotationMatrix, m_obb);
}
