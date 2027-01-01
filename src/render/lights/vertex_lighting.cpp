/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "vertex_lighting.hh"

#include <EASTL/algorithm.h>
#include <EASTL/array.h>

#include <psyqo/alloc.h>
#include <psyqo/gte-kernels.hh>

using PackedVec3 = psyqo::GTE::PackedVec3;

namespace {

// 2^30 / sqrt(x) for x from 2^30 up to 2^32, in 96 steps of 2^25. no square roots needed when lighting a vertex
constexpr int INV_SQRT_FIRST = 32;
consteval eastl::array<uint16_t, 96> MakeInvSqrtTable(void) {
	eastl::array<uint16_t, 96> table = {};
	for (int i = 0; i < 96; i++) {
		const double x = (INV_SQRT_FIRST + i + 0.5) * (1 << 25);
		double root = 65536.0;
		for (int j = 0; j < 20; j++) {
			root = (root + x / root) / 2;
		}
		table[i] = uint16_t((1 << 30) / root + 0.5);
	}
	return table;
}
constexpr auto s_invSqrt = MakeInvSqrtTable();

// a light moved into the space of the mesh, in raw values. 128 is 1.0_ws
struct LocalLight {
	int32_t x, y, z;
	uint32_t radiusSq;
	uint32_t invRadius; // 2^22 / radius
	int32_t r, g, b;
};

// the GTE registers are 16 bit, and so is a vertex
constexpr int32_t MAX_LIGHT_RADIUS = INT16_MAX;
constexpr int32_t MIN_LIGHT_RADIUS = 32;

inline uint32_t MulHigh(uint32_t a, uint32_t b) { return (uint64_t(a) * b) >> 32; }

inline uint32_t LeadingZeros(uint32_t value) {
	psyqo::GTE::write<psyqo::GTE::Register::LZCS, psyqo::GTE::Safe>(value);
	return psyqo::GTE::readRaw<psyqo::GTE::Register::LZCR>();
}

// raw value of `a.b`, both of them raw
inline int32_t DotColumn(const psyqo::Matrix33& m, int column, const psyqo::Vec3& v) {
	auto row = [&](int i) {
		const auto& vec = m.vs[i];
		return column == 0 ? vec.x.value : column == 1 ? vec.y.value : vec.z.value;
	};
	return (int64_t(row(0)) * v.x.value + int64_t(row(1)) * v.y.value + int64_t(row(2)) * v.z.value) >> 12;
}

// adds what one light does to a corner. this is the same sum as for the normal point lights, so the cosine of the angle
// times (1 - distance / radius), only that the distance and the direction are those of the vertex
inline void AddLight(const LocalLight& light, const PackedVec3& vert, const PackedVec3& normal, int32_t* rgb) {
	const int32_t dx = light.x - vert.x.value, dy = light.y - vert.y.value, dz = light.z - vert.z.value;

	// facing away from the light
	const int32_t facing = normal.x.value * dx + normal.y.value * dy + normal.z.value * dz;
	if (facing <= 0) {
		return;
	}

	const uint32_t distanceSq = dx * dx + dy * dy + dz * dz;
	if (distanceSq >= light.radiusSq) {
		return;
	}

	// shift it up by an even amount so it's always inside of the table. half of that is how much the root is shifted up
	const uint32_t shift = LeadingZeros(distanceSq) & ~1;
	const uint32_t halfShift = shift >> 1;
	const uint32_t scaledSq = distanceSq << shift;
	const uint32_t invSqrt = s_invSqrt[(scaledSq >> 25) - INV_SQRT_FIRST];

	const int32_t cosine = MulHigh(uint32_t(facing) << halfShift, invSqrt << 2);
	const int32_t fade = 4096 - int32_t((MulHigh(scaledSq, invSqrt) * light.invRadius) >> (halfShift + 8));
	if (fade <= 0) {
		return;
	}

	const int32_t strength = (cosine * fade) >> 12;
	rgb[0] += (strength * light.r) >> 7;
	rgb[1] += (strength * light.g) >> 7;
	rgb[2] += (strength * light.b) >> 7;
}

// makes the block for a mesh, without any light in it yet. what it does work out is which corners are going to get the
// same light. faces next to each other share vertices, so on a flat wall up to four corners have the same position and
// normal, and only the first one of them needs the maths. this is done once for each block, so it's fine that it takes
// a while
VertexLighting* MakeVertexLighting(const MeshBin* mesh) {
	// a corner is one vertex of one face, so a vertex that four faces share counts four times
	uint32_t cornerCount = 0;
	for (uint32_t i = 0; i < mesh->facesCount; i++) {
		cornerCount += mesh->facesData[i].isQuad ? 4 : 3;
	}

	// one allocation for everything: the struct, then the light of every corner, then `firstCorners`
	auto* lighting =
		(VertexLighting*)psyqo_malloc(sizeof(VertexLighting) + (sizeof(PackedVec3) + sizeof(int16_t)) * cornerCount);

	// two lists in one allocation, only needed in here. `lastCorners` has the last corner we've seen on each vertex,
	// and `previousCorners` has the one before that for each corner. so starting at `lastCorners` and following
	// `previousCorners` goes through every corner on that vertex so far, until it gets to -1
	auto* lastCorners = (int16_t*)psyqo_malloc(sizeof(int16_t) * (mesh->vertexCount + cornerCount));
	if (!lighting || !lastCorners) {
		psyqo_free(lighting);
		psyqo_free(lastCorners);
		return nullptr;
	}

	*lighting = {}; // no lights, so it always counts as changed
	lighting->mesh = mesh;
	lighting->cornerCount = cornerCount;

	auto* previousCorners = lastCorners + mesh->vertexCount;
	eastl::fill(lastCorners, previousCorners, -1); // nothing seen on any vertex yet

	// we need to look back at the normals of earlier corners, and those are spread out over the quads and tris. the
	// space for the light is free until `LightCorners` fills it in, and a normal is the same size, so they go in there
	// for now
	auto* seenNormals = lighting->corners();
	auto* firstCorners = lighting->firstCorners();
	int16_t ix = 0;
	for (uint32_t i = 0; i < mesh->facesCount; i++) {
		const auto& face = mesh->facesData[i];
		const auto* quad = face.isQuad ? &mesh->quads[face.rendererFaceIx] : nullptr;
		const auto* tri = face.isQuad ? nullptr : &mesh->tris[face.rendererFaceIx];
		const auto* vertIxs = quad ? quad->vertIxs : tri->vertIxs;
		const auto* normals = quad ? quad->normals : tri->normals;

		for (int j = 0; j < (quad ? 4 : 3); j++, ix++) {
			const auto& normal = seenNormals[ix] = normals[j];
			auto& last = lastCorners[vertIxs[j]];

			// it's the first one unless we find an earlier corner on this vertex with the same normal. the edge of a
			// crate for example has the same vertex in two faces that point in different directions, so those don't
			// match
			firstCorners[ix] = ix;
			for (int16_t k = last; k != -1; k = previousCorners[k]) {
				const auto& other = seenNormals[k];
				if (other.x.value == normal.x.value && other.y.value == normal.y.value &&
					other.z.value == normal.z.value) {
					firstCorners[ix] = firstCorners[k];
					break;
				}
			}

			// put this corner at the start of the list for its vertex
			previousCorners[ix] = last;
			last = ix;
		}
	}

	psyqo_free(lastCorners);
	return lighting;
}

// word by word, `memcmp` takes far longer and this is done for every object in every frame
template <typename T> bool IsSame(const T& a, const T& b) {
	static_assert(sizeof(T) % 4 == 0 && alignof(T) >= 4);
	const auto* wordsA = reinterpret_cast<const uint32_t*>(&a);
	const auto* wordsB = reinterpret_cast<const uint32_t*>(&b);
	for (size_t i = 0; i < sizeof(T) / 4; i++) {
		if (wordsA[i] != wordsB[i]) {
			return false;
		}
	}
	return true;
}

} // namespace

bool UpdateVertexLighting(VertexLighting*& lighting, const MeshBin* mesh, const psyqo::Vec3& pos,
						  const psyqo::Matrix33& rotation, eastl::span<const PointLight> lights,
						  const psyqo::Matrix33* lightDirections, const psyqo::Matrix33* lightColours) {
	// not the same size for every mesh, so a different LOD needs a new one
	if (!lighting || lighting->mesh != mesh) {
		psyqo_free(lighting);
		lighting = MakeVertexLighting(mesh);
		if (!lighting) {
			return false;
		}
	}

	const bool hasNormalLights = lightDirections != nullptr;
	bool same = lighting->lightCount == lights.size() && lighting->hasNormalLights == hasNormalLights &&
				IsSame(lighting->pos, pos) && IsSame(lighting->rotation, rotation);
	for (size_t i = 0; same && i < lights.size(); i++) {
		same = IsSame(lighting->lights[i], lights[i]);
	}
	if (same && hasNormalLights) {
		same = IsSame(lighting->lightDirections, *lightDirections) && IsSame(lighting->lightColours, *lightColours);
	}
	if (same) {
		return false;
	}

	lighting->lightCount = lights.size();
	lighting->hasNormalLights = hasNormalLights;
	lighting->pos = pos;
	lighting->rotation = rotation;
	eastl::copy(lights.begin(), lights.end(), lighting->lights);
	if (hasNormalLights) {
		lighting->lightDirections = *lightDirections;
		lighting->lightColours = *lightColours;
	}

	return true;
}

void LightCorners(VertexLighting& lighting) {
	const auto* mesh = lighting.mesh;
	const auto lightCount = lighting.lightCount;

	// move the lights rather than every vertex
	LocalLight localLights[MAX_POINT_LIGHTS_PER_OBJECT];
	for (uint32_t i = 0; i < lightCount; i++) {
		const auto& light = lighting.lights[i];
		const auto diff = light.pos - lighting.pos;
		const int32_t radius = eastl::clamp(light.radius.value, MIN_LIGHT_RADIUS, MAX_LIGHT_RADIUS);
		localLights[i] = {DotColumn(lighting.rotation, 0, diff),
						  DotColumn(lighting.rotation, 1, diff),
						  DotColumn(lighting.rotation, 2, diff),
						  uint32_t(radius * radius),
						  (1u << 22) / radius,
						  light.colour.r,
						  light.colour.g,
						  light.colour.b};
	}

	auto* corners = lighting.corners();
	const auto* firstCorners = lighting.firstCorners();
	int32_t ix = 0;
	for (uint32_t i = 0; i < mesh->facesCount; i++) {
		const auto& face = mesh->facesData[i];
		const auto* quad = face.isQuad ? &mesh->quads[face.rendererFaceIx] : nullptr;
		const auto* tri = face.isQuad ? nullptr : &mesh->tris[face.rendererFaceIx];
		const auto* verts = quad ? quad->verts : tri->verts;
		const auto* normals = quad ? quad->normals : tri->normals;

		for (int j = 0; j < (quad ? 4 : 3); j++, ix++) {
			if (firstCorners[ix] != ix) {
				corners[ix] = corners[firstCorners[ix]];
				continue;
			}

			// the normal lights, which have one direction for the whole object
			int32_t rgb[3] = {0, 0, 0};
			if (lighting.hasNormalLights) {
				psyqo::GTE::writeSafe<psyqo::GTE::PseudoRegister::V0>(normals[j]);
				psyqo::GTE::Kernels::ll();
				psyqo::GTE::Kernels::mvmva<psyqo::GTE::Kernels::MX::LC, psyqo::GTE::Kernels::MV::IR>();
				rgb[0] = psyqo::GTE::readRaw<psyqo::GTE::Register::MAC1>();
				rgb[1] = psyqo::GTE::readRaw<psyqo::GTE::Register::MAC2>();
				rgb[2] = psyqo::GTE::readRaw<psyqo::GTE::Register::MAC3>();
			}

			for (uint32_t k = 0; k < lightCount; k++) {
				AddLight(localLights[k], verts[j], normals[j], rgb);
			}

			corners[ix].x.value = eastl::min<int32_t>(rgb[0], INT16_MAX);
			corners[ix].y.value = eastl::min<int32_t>(rgb[1], INT16_MAX);
			corners[ix].z.value = eastl::min<int32_t>(rgb[2], INT16_MAX);
		}
	}
}
