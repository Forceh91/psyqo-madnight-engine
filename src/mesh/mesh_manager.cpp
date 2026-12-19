/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "mesh_manager.hh"
#include "../helpers/archive.hh"
#include "../madnight.hh"
#include "psyqo/gte-registers.hh"
#include "skeleton/skeleton.hh"

#include <EASTL/string.h>
#include <psyqo/alloc.h>
#include <psyqo/fixed-point.hh>
#include <psyqo/soft-math.hh>
#include <psyqo/xprintf.h>

psyqo::Coroutine<> MeshManager::LoadMesh(const eastl::string_view& meshName, MeshBin** meshOut) {
	// make sure we get a valid response at least
	*meshOut = nullptr;

	// is it already loaded?
	auto* pMesh = IsMeshLoaded(meshName);
	if (pMesh != nullptr) {
		*meshOut = pMesh;
		co_return;
	}

	// is there space for this mesh?
	auto meshIx = m_pool.Acquire();
	if (meshIx == -1) {
		co_return;
	}

	auto buffer = co_await g_madnightEngine.m_archiveHelper.LoadFile(meshName);

	void* data = buffer.data();
	size_t size = buffer.size();
	if (data == nullptr || size == 0) {
		buffer.clear();
		m_pool.Free(meshIx);
		printf("MESH: Failed to load mesh or it has no file size.\n");
		co_return;
	}

	// basic struct setup and blanking out of the meshbin struct
	auto* loadedMesh = m_pool.Get(meshIx);
	*loadedMesh = {};
	loadedMesh->id = meshIx;
	loadedMesh->isLoaded = false;
	loadedMesh->meshNameHash = HashName(meshName);
	loadedMesh->mesh = {};

	auto& mesh = loadedMesh->mesh;

	// get ready with our buffer
	unsigned char* ptr = (unsigned char*)data;

	// meshbin header
	// check the magic
	eastl::fixed_string<char, 7> magic;
	magic.assign(reinterpret_cast<char*>(ptr), 7);
	if (magic.compare("MESHBIN")) {
		printf("MESH: Header is invalid. aborting (%s).\n", magic.c_str());
		*loadedMesh = {};
		buffer.clear();
		m_pool.Free(meshIx);
		co_return;
	}
	ptr += 7;

	// version + type
	uint8_t version;
	__builtin_memcpy(&version, ptr, sizeof(uint8_t));
	ptr += sizeof(uint8_t);

	uint8_t type;
	__builtin_memcpy(&type, ptr, sizeof(uint8_t));
	ptr += sizeof(uint8_t);

	// subheader (counts basically)
	__builtin_memcpy(&loadedMesh->mesh.vertexCount, ptr, sizeof(uint32_t)); // 4 bytes
	ptr += sizeof(uint32_t);

	__builtin_memcpy(&loadedMesh->mesh.indicesCount, ptr, sizeof(uint32_t)); // 4 bytes
	ptr += sizeof(uint32_t);

	__builtin_memcpy(&loadedMesh->mesh.facesCount, ptr, sizeof(uint32_t)); // 4 bytes
	ptr += sizeof(uint32_t);

	__builtin_memcpy(&loadedMesh->mesh.normalsCount, ptr, sizeof(uint32_t)); // 4 bytes
	ptr += sizeof(uint32_t);

	__builtin_memcpy(&loadedMesh->mesh.uvCount, ptr, sizeof(uint32_t)); // 4 bytes
	ptr += sizeof(uint32_t);

	// skeleton exists and how many bones?
	// v2 onwards has skeleton data
	if (version > 1) {
		__builtin_memcpy(&loadedMesh->mesh.hasSkeleton, ptr++, sizeof(uint8_t)); // 1 byte
		__builtin_memcpy(&loadedMesh->mesh.numBones, ptr++, sizeof(uint8_t));	 // 1 byte

		// more bones than the skeleton can hold. loading a prefix would leave numBones
		// describing bones that aren't there, and everything downstream loops on numBones
		if (loadedMesh->mesh.hasSkeleton && loadedMesh->mesh.numBones > MAX_BONES) {
			printf("MESH: Mesh has %d bones, max is %d, aborting load.\n", loadedMesh->mesh.numBones, MAX_BONES);
			*loadedMesh = {};
			buffer.clear();
			m_pool.Free(meshIx);
			co_return;
		}
	}

	// do we have too many faces?
	if (loadedMesh->mesh.facesCount >= MAX_FACES_PER_MESH) {
		printf("MESH: Mesh has too many faces, aborting load.\n");
		*loadedMesh = {};
		buffer.clear();
		m_pool.Free(meshIx);
		co_return;
	}

	size_t facesSize = sizeof(RendererFace) * mesh.facesCount;
	mesh.facesData = (RendererFace*)psyqo_malloc(facesSize);

	// read the verts
	size_t verticesSize = sizeof(psyqo::Vec3) * loadedMesh->mesh.vertexCount;
	psyqo::Vec3* verticesData = (psyqo::Vec3*)psyqo_malloc(verticesSize);

	for (int32_t i = 0; i < loadedMesh->mesh.vertexCount; i++) {
		__builtin_memcpy(&verticesData[i].x.value, ptr, sizeof(int32_t));
		ptr += sizeof(int32_t);

		__builtin_memcpy(&verticesData[i].y.value, ptr, sizeof(int32_t));
		ptr += sizeof(int32_t);

		__builtin_memcpy(&verticesData[i].z.value, ptr, sizeof(int32_t));
		ptr += sizeof(int32_t);
	}

	// read the vert colours data
	size_t verticesPaintSize = sizeof(MeshBinVertexColours) * loadedMesh->mesh.vertexCount;
	auto vertexColoursData = (MeshBinVertexColours*)psyqo_malloc(verticesPaintSize);
	__builtin_memcpy(vertexColoursData, ptr, verticesPaintSize);
	ptr += verticesPaintSize;

	// read the verts indices
	size_t vertexIndicesSize = sizeof(MeshBinIndex) * loadedMesh->mesh.indicesCount;

	auto startOfVertexIndices = ptr;

	// theres always 4 vertex indices regardless of if its a quad or a tri (tri is -1 for i2)
	int16_t triFaceCount = 0, quadFaceCount = 0, vertIndex = 0xFFFF;
	for (int i = 0; i < mesh.facesCount; i++) {
		// ignore the first vert
		ptr += 2;

		// tris have i2 set to -1
		__builtin_memcpy(&vertIndex, ptr, sizeof(vertIndex));
		if (vertIndex == -1) {
			mesh.facesData[i] = {false, triFaceCount};
			triFaceCount++;
		} else {
			mesh.facesData[i] = {true, quadFaceCount};
			quadFaceCount++;
		}

		// move forward 3 vertex indices (i2, i3, i4)
		ptr += 6;
	}

	// go back to the start of the vertex indices
	ptr = startOfVertexIndices;

	// allocate the correct amount of renderquads
	mesh.quads = (RendererQuad*)psyqo_malloc(sizeof(RendererQuad) * quadFaceCount);
	mesh.tris = (RendererTri*)psyqo_malloc(sizeof(RendererTri) * triFaceCount);

	// add in the vertices info
	for (int i = 0, quadFace = 0, triFace = 0; i < mesh.facesCount; i++) {
		int16_t indices[4] = {};

		// load in the 4 indicies
		for (int j = 0; j < 4; j++) {
			__builtin_memcpy(&indices[j], ptr, sizeof(int16_t));
			ptr += sizeof(int16_t);
		}

		const bool isQuad = indices[1] != -1;
		for (int j = 0, triIx = 0; j < 4; j++) {
			if (indices[j] == -1) {
				continue;
			}

			auto packedVertex = psyqo::GTE::PackedVec3(verticesData[indices[j]]);
			auto colour = vertexColoursData[indices[j]];

			if (isQuad) {
				mesh.quads[quadFace].verts[j] = packedVertex;
				mesh.quads[quadFace].vertIxs[j] = indices[j];
				mesh.quads[quadFace].boneAdjustedVerts = nullptr;
				mesh.quads[quadFace].colours[j] = {colour.r, colour.g, colour.b};
				mesh.quads[quadFace].normals[j] = {};
				mesh.quads[quadFace].uvA = {};
				mesh.quads[quadFace].uvB = {};
				mesh.quads[quadFace].uvC = {};
				mesh.quads[quadFace].uvD = {};
			} else {
				mesh.tris[triFace].verts[triIx] = packedVertex;
				mesh.tris[triFace].vertIxs[triIx] = indices[j];
				mesh.tris[triFace].boneAdjustedVerts = nullptr;
				mesh.tris[triFace].colours[triIx] = {colour.r, colour.g, colour.b};
				mesh.tris[triFace].normals[triIx] = {};
				mesh.tris[triFace].uvA = {};
				mesh.tris[triFace].uvB = {};
				mesh.tris[triFace].uvC = {};

				triIx++;
			}
		}

		if (isQuad) {
			quadFace++;
		} else {
			triFace++;
		}
	}

	psyqo_free(verticesData);
	psyqo_free(vertexColoursData);

	// read the normals data
	size_t normalsSize = sizeof(psyqo::Vec3) * loadedMesh->mesh.normalsCount;
	auto normalsData = (psyqo::Vec3*)psyqo_malloc(normalsSize);

	for (int i = 0; i < loadedMesh->mesh.normalsCount; i++) {
		__builtin_memcpy(&normalsData[i].x.value, ptr, sizeof(int16_t));
		ptr += sizeof(int16_t);

		__builtin_memcpy(&normalsData[i].y.value, ptr, sizeof(int16_t));
		ptr += sizeof(int16_t);

		__builtin_memcpy(&normalsData[i].z.value, ptr, sizeof(int16_t));
		ptr += sizeof(int16_t);
	}

	for (int i = 0, quadFace = 0, triFace = 0; i < mesh.facesCount; i++) {
		int16_t indices[4] = {};

		// load in the 4 indicies
		for (int j = 0; j < 4; j++) {
			__builtin_memcpy(&indices[j], ptr, sizeof(int16_t));
			ptr += sizeof(int16_t);
		}

		const bool isQuad = mesh.facesData[i].isQuad;
		for (int j = 0, triIx = 0; j < 4; j++) {
			// skip index 1 for tris
			if (!isQuad && j == 1) {
				continue;
			}

			// if theres nothing here dont write, but make sure we increase tri ix
			if (indices[j] == -1) {
				triIx++;
				continue;
			}

			auto packedNormal = psyqo::GTE::PackedVec3(normalsData[indices[j]]);
			auto& renderFaceIx = mesh.facesData[i].rendererFaceIx;
			if (isQuad) {
				mesh.quads[renderFaceIx].normals[j] = packedNormal;
			} else {
				mesh.tris[renderFaceIx].normals[triIx++] = packedNormal;
			}
		}

		if (isQuad) {
			quadFace++;
		} else {
			triFace++;
		}
	}

	psyqo_free(normalsData);

	// read the uv data
	size_t uvSize = sizeof(psyqo::PrimPieces::UVCoords) * loadedMesh->mesh.uvCount;
	auto uvData = (psyqo::PrimPieces::UVCoords*)psyqo_malloc(uvSize);
	__builtin_memcpy(uvData, ptr, uvSize);
	ptr += uvSize;

	for (int i = 0; i < mesh.facesCount; i++) {
		int16_t indices[4] = {};

		// load in the 4 indicies
		for (int j = 0; j < 4; j++) {
			__builtin_memcpy(&indices[j], ptr, sizeof(int16_t));
			ptr += sizeof(int16_t);
		}

		// a mesh without uvs has every uv index set to -1, so those uvs stay blank
		auto uv = [&](int j) -> psyqo::PrimPieces::UVCoords {
			return indices[j] == -1 ? psyqo::PrimPieces::UVCoords{} : uvData[indices[j]];
		};

		// quad or tri comes from the vertex indices, the uv indices can't tell us
		const auto& face = mesh.facesData[i];
		if (face.isQuad) {
			auto& quad = mesh.quads[face.rendererFaceIx];
			quad.uvA = uv(0);
			quad.uvB = uv(1);
			quad.uvC = {uv(2).u, uv(2).v, 0};
			quad.uvD = {uv(3).u, uv(3).v, 0};
		} else {
			auto& tri = mesh.tris[face.rendererFaceIx];
			tri.uvA = uv(0);
			tri.uvB = uv(2);
			tri.uvC = {uv(3).u, uv(3).v, 0};
		}
	}

	psyqo_free(uvData);

	// load aabb min data
	int16_t tempVal = 0;
	__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
	ptr += sizeof(int16_t);

	loadedMesh->mesh.collisionBox.min.x.value = static_cast<int32_t>(tempVal);

	__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
	ptr += sizeof(int16_t);

	loadedMesh->mesh.collisionBox.min.y.value = static_cast<int32_t>(tempVal);

	__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
	ptr += sizeof(int16_t);

	loadedMesh->mesh.collisionBox.min.z.value = static_cast<int32_t>(tempVal);

	// load aabb max data
	__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
	ptr += sizeof(int16_t);

	loadedMesh->mesh.collisionBox.max.x.value = static_cast<int32_t>(tempVal);

	__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
	ptr += sizeof(int16_t);

	loadedMesh->mesh.collisionBox.max.y.value = static_cast<int32_t>(tempVal);

	__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
	ptr += sizeof(int16_t);

	loadedMesh->mesh.collisionBox.max.z.value = static_cast<int32_t>(tempVal);

	// load bounding sphere
	if (version >= 3) {
		tempVal = 0;
		__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
		ptr += sizeof(int16_t);
		loadedMesh->mesh.bsphere.centre.x.value = static_cast<int32_t>(tempVal);

		__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
		ptr += sizeof(int16_t);
		loadedMesh->mesh.bsphere.centre.y.value = static_cast<int32_t>(tempVal);

		__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
		ptr += sizeof(int16_t);
		loadedMesh->mesh.bsphere.centre.z.value = static_cast<int32_t>(tempVal);

		__builtin_memcpy(&loadedMesh->mesh.bsphere.radius, ptr, sizeof(int32_t));
		loadedMesh->mesh.bsphere.radius += 6 * 128; // add a bit of leeway to the sphere
		ptr += sizeof(int32_t);						// actually step past this so we don't corrupt the bones
	}

	// if we didn't get bounding radius from the MB file, figure a rough one out
	if (loadedMesh->mesh.bsphere.radius == 0) {
		loadedMesh->mesh.bsphere.centre = (loadedMesh->mesh.collisionBox.min + loadedMesh->mesh.collisionBox.max) / 2;

		// figure out a sphere bounding box radius
		auto d = loadedMesh->mesh.collisionBox.max - loadedMesh->mesh.collisionBox.min;
		int32_t sum = d.x.integer() * d.x.integer() + d.y.integer() * d.y.integer() + d.z.integer() * d.z.integer();

		// radius = half diagonal, >> 1 is divide by 2 in fp12
		loadedMesh->mesh.bsphere.radius = (psyqo::SoftMath::squareRoot(1.0_fp * sum) >> 1).integer();
	}

	// load skeleton bones
	if (version > 1 && loadedMesh->mesh.hasSkeleton) {
		loadedMesh->mesh.skeleton = (Skeleton*)psyqo_malloc(sizeof(Skeleton));

		for (int i = 0; i < mesh.facesCount; i++) {
			auto& face = mesh.facesData[i];
			auto const vertCount = (face.isQuad ? 4 : 3);
			auto*& boneAdjustedVerts = face.isQuad ? mesh.quads[face.rendererFaceIx].boneAdjustedVerts
												   : mesh.tris[face.rendererFaceIx].boneAdjustedVerts;
			boneAdjustedVerts = (psyqo::GTE::PackedVec3*)psyqo_malloc(sizeof(psyqo::GTE::PackedVec3) * vertCount);

			for (int32_t i = 0; i < vertCount; i++) {
				boneAdjustedVerts[i] =
					face.isQuad ? mesh.quads[face.rendererFaceIx].verts[i] : mesh.tris[face.rendererFaceIx].verts[i];
			}
		}

		*loadedMesh->mesh.skeleton = {};
		for (auto i = 0; i < MAX_BONES; i++) {
			loadedMesh->mesh.skeleton->bones[i].id = -1;
		}

		// number of bones
		loadedMesh->mesh.skeleton->numBones = loadedMesh->mesh.numBones;

		// individual bone data
		for (int32_t i = 0; i < loadedMesh->mesh.numBones; i++) {
			loadedMesh->mesh.skeleton->bones[i].id = i;
			tempVal = 0;

			// parent bone
			__builtin_memcpy(&loadedMesh->mesh.skeleton->bones[i].parent, ptr++, sizeof(int8_t)); // 1 byte

			// local pos
			__builtin_memcpy(&loadedMesh->mesh.skeleton->bones[i].localPos.x.value, ptr, sizeof(int32_t)); // 4 bytes
			ptr += sizeof(int32_t);

			__builtin_memcpy(&loadedMesh->mesh.skeleton->bones[i].localPos.y.value, ptr, sizeof(int32_t)); // 4 bytes
			ptr += sizeof(int32_t);

			__builtin_memcpy(&loadedMesh->mesh.skeleton->bones[i].localPos.z.value, ptr, sizeof(int32_t)); // 4 bytes
			ptr += sizeof(int32_t);

			// local rotation
			__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
			loadedMesh->mesh.skeleton->bones[i].localRotation.w.value = tempVal;
			ptr += sizeof(int16_t);

			__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
			loadedMesh->mesh.skeleton->bones[i].localRotation.x.value = tempVal;
			ptr += sizeof(int16_t);

			__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
			loadedMesh->mesh.skeleton->bones[i].localRotation.y.value = tempVal;
			ptr += sizeof(int16_t);

			__builtin_memcpy(&tempVal, ptr, sizeof(int16_t));
			loadedMesh->mesh.skeleton->bones[i].localRotation.z.value = tempVal;
			ptr += sizeof(int16_t);

			// mark as dirty initially
			loadedMesh->mesh.skeleton->bones[i].isDirty = true;
		}

		// map a bone id to a vertex ix
		size_t boneForVertexSize = sizeof(uint8_t) * loadedMesh->mesh.vertexCount;
		loadedMesh->mesh.boneForVertex = (uint8_t*)psyqo_malloc(boneForVertexSize);
		__builtin_memcpy(loadedMesh->mesh.boneForVertex, ptr, boneForVertexSize);
		ptr += boneForVertexSize;
	}

	// mark mesh as loaded
	loadedMesh->isLoaded = true;

	// now generate the skeleton bones matrix's + bindpose etc.
	if (loadedMesh->mesh.hasSkeleton) {
		g_madnightEngine.m_skeletonController.UpdateSkeletonBoneMatrices(loadedMesh->mesh.skeleton);
	}

	// free the data
	buffer.clear();

	// give back the pointer to this mesh
	*meshOut = &loadedMesh->mesh;

	printf("MESH: Successfully loaded mesh of %d bytes into memory.\n", size);
}

MeshBin* MeshManager::IsMeshLoaded(const eastl::string_view& meshName) { return IsMeshLoaded(HashName(meshName)); }

MeshBin* MeshManager::IsMeshLoaded(uint64_t meshNameHash) {
	for (auto i = 0; i < MAX_LOADED_MESHES; i++) {
		// find the first loaded mesh that matches this mesh_name
		auto* loadedMesh = m_pool.Get(i);
		if (loadedMesh && loadedMesh->isLoaded && loadedMesh->meshNameHash == meshNameHash) {
			return &loadedMesh->mesh;
		}
	}

	// can't find a mesh with this file name
	return nullptr;
}

void MeshManager::UnloadMesh(const eastl::string_view& mesh_name) {
	uint64_t meshNameHash = HashName(mesh_name);

	for (auto i = 0; i < MAX_LOADED_MESHES; i++) {
		// find the first loaded mesh that matches this mesh_name
		auto* loaded_mesh = m_pool.Get(i);
		if (loaded_mesh && loaded_mesh->isLoaded && meshNameHash == loaded_mesh->meshNameHash) {
			FreeLoadedMesh(loaded_mesh);
			break;
		}
	}
}

void MeshManager::FreeLoadedMesh(LoadedMeshBin* mesh) {
	if (!mesh) {
		return;
	}

	m_pool.Free(mesh->id);

	if (mesh->mesh.hasSkeleton && mesh->mesh.skeleton) {
		psyqo_free(mesh->mesh.skeleton);
		psyqo_free(mesh->mesh.boneForVertex);

		for (int i = 0; i < mesh->mesh.facesCount; i++) {
			auto& faceData = mesh->mesh.facesData[i];
			if (faceData.isQuad) {
				psyqo_free(mesh->mesh.quads[faceData.rendererFaceIx].boneAdjustedVerts);
			} else {
				psyqo_free(mesh->mesh.tris[faceData.rendererFaceIx].boneAdjustedVerts);
			}
		}
	}

	psyqo_free(mesh->mesh.facesData);
	psyqo_free(mesh->mesh.quads);
	psyqo_free(mesh->mesh.tris);

	*mesh = {};
}

void MeshManager::GetMeshFromName(const eastl::string_view& meshName, MeshBin** meshOut) {
	*meshOut = IsMeshLoaded(meshName);
}

void MeshManager::Dump(void) {
	// clear out every instance of loaded_mesh, putting it back to zero
	for (auto i = 0; i < MAX_LOADED_MESHES; i++) {
		FreeLoadedMesh(m_pool.Get(i));
	}

	m_pool.Dump();
}
