/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "../../mesh/mesh_manager.hh"
#include "point_light.hh"

#include <EASTL/span.h>

#include <psyqo/gte-registers.hh>
#include <psyqo/matrix.hh>
#include <psyqo/vector.hh>

// how much light reaches each corner of a mesh, for one game object. it's kept from frame to frame, and only worked out
// again when something in here changes
struct VertexLighting {
	const MeshBin* mesh = nullptr;
	psyqo::Vec3 pos = {};
	psyqo::Matrix33 rotation = {};
	// the normal point lights that reach the object as well, as the GTE gets them. only set if there are any
	bool hasNormalLights = false;
	psyqo::Matrix33 lightDirections = {};
	psyqo::Matrix33 lightColours = {};
	PointLight lights[MAX_POINT_LIGHTS_PER_OBJECT] = {};
	uint32_t lightCount = 0;

	uint32_t cornerCount = 0;

	// red, green and blue for every corner, face by face in the order of `facesData`. 1.0 is the vertex colour as it is
	psyqo::GTE::PackedVec3* corners(void) { return reinterpret_cast<psyqo::GTE::PackedVec3*>(this + 1); }
	// for every corner, the first one with the same vertex and normal. its light is copied rather than worked out again
	int16_t* firstCorners(void) { return reinterpret_cast<int16_t*>(corners() + cornerCount); }
};

// gets everything ready for `LightCorners`, and returns whether that's needed. `lighting` is allocated in here, and has
// to be freed by whoever owns it. it's `nullptr` after this if there was no memory left for it. leave out the light and
// colour matrix if there are no normal point lights
bool UpdateVertexLighting(VertexLighting*& lighting, const MeshBin* mesh, const psyqo::Vec3& pos,
						  const psyqo::Matrix33& rotation, eastl::span<const PointLight> lights,
						  const psyqo::Matrix33* lightDirections, const psyqo::Matrix33* lightColours);

// works out the light for every corner. the GTE needs to have the light and colour matrix already
void LightCorners(VertexLighting& lighting);
