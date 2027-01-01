/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "../font/font_manager.hh"
#include "../mesh/mesh_manager.hh"
#include "../textures/texture_manager.hh"
#include "camera.hh"
#include "lighting.hh"
#include "renderer_face_types.hh"

#include <EASTL/array.h>

#include <psyqo/bump-allocator.hh>
#include <psyqo/fixed-point.hh>
#include <psyqo/fragments.hh>
#include <psyqo/gpu.hh>
#include <psyqo/matrix.hh>
#include <psyqo/ordering-table.hh>
#include <psyqo/primitives/common.hh>
#include <psyqo/primitives/control.hh>
#include <psyqo/primitives/quads.hh>
#include <psyqo/primitives/sprites.hh>
#include <psyqo/primitives/triangles.hh>

static constexpr uint16_t ORDERING_TABLE_SIZE = 3'000;

// a primitive whose ordering table depth is 0 or past the last bucket is not drawn
inline constexpr bool IsOutsideOrderingTable(uint32_t zIndex) { return zIndex == 0 || zIndex >= ORDERING_TABLE_SIZE; }
// this is for each frame, so double what this number is is used up in RAM. 5'000 of it is for text: each glyph a
// FontRenderer draws takes 20 bytes (a Sprite fragment) and each Print another 8 (its TPage)
static constexpr uint32_t BUMP_ALLOCATOR_BYTES = 130'000;
static constexpr uint8_t SUBDIVISION_MIN_DISTANCE =
	1; // after view space transformation. stuff behind the camera is clamped to 0 so this tries to prevent us sub
	   // dividing stuff we can't see
static constexpr uint16_t SUBDIVISION_MAX_DISTANCE = 750; // after view space transformation
// a node whose projected screen bounding box has its longer side below this many pixels is not
// split further (0 = off)
static constexpr uint16_t SUBDIVISION_SCREEN_CUTOFF = 32;
static constexpr uint8_t SUBDIVISION_MAX_DEPTH = 2; // how deep to go when doing sub-division
static constexpr uint8_t MAX_SPRITE_FRAGMENTS = 40; // per frame, shared by every RenderSprite caller
static constexpr psyqo::Color c_loadingBackgroundColour = {.r = 0, .g = 0, .b = 0};
// the built in system font: its atlas goes at the top of this texture page, its CLUTs (one row per plane) at the
// bottom of the 64x48 block the psyqo system font used to take, so it fits in the space it always had
static constexpr psyqo::Vertex SYSTEM_FONT_VRAM_POS = {960, 256};
static constexpr psyqo::Vertex SYSTEM_FONT_CLUT_POS = {960, 300};

using OT = psyqo::OrderingTable<ORDERING_TABLE_SIZE>;
using BA = psyqo::BumpAllocator<BUMP_ALLOCATOR_BYTES>;

struct FaceData {
	const TimFile* texture;
	const psyqo::PrimPieces::TPageAttr tpage;
	const psyqo::Rect uvOffset;
	BA& bumpAllocator;
	OT& orderingTable;
	const bool isAdvancedFog;
	const bool useQuickAdvancedFogPass;
	const psyqo::Color* lodColour; // draws every face in this one colour when it's set, `texture` is `nullptr` then
};

struct ProcessFaceData {
	const MeshBin* mesh;
	const FaceData* faceData;
	// the light at every corner if advanced point lights reach the object, otherwise `nullptr`. it goes through the GTE
	// in place of the normals, with a light and colour matrix that leave it as it is
	const psyqo::GTE::PackedVec3* cornerLight;
};

class Renderer final {
	static Renderer* m_instance;
	static FontBin m_systemFont;

	psyqo::GPU& m_gpu;
	uint32_t m_lastFrameCounter = 0;
	uint32_t m_renderCount = 0;

	// bytes of the bump allocator a whole frame used, read just before `Process` resets it, and the most since boot
	uint32_t m_lastFrameAllocatorBytes = 0;
	uint32_t m_peakAllocatorBytes = 0;
	Camera* m_activeCamera = nullptr;

	// used when a game object has the `RF_QUICK_ADVANCED_FOG` render flag
	psyqo::Fragments::SimpleFragment<psyqo::Prim::Quad>* m_quickAdvancedFogOverlayQuad = nullptr;
	uint32_t m_qafSmallestZ = ORDERING_TABLE_SIZE - 1;
	int16_t m_qafOverlayMinX, m_qafOverlayMinY, m_qafOverlayMaxX, m_qafOverlayMaxY;
	uint32_t m_qafIR0 = 0;
	uint32_t m_qafIROCount = 0;

	// create 2 ordering tables, one for each frame buffer
	OT m_orderingTables[2];

	// when using ordering tables we also need to sort fill commands as well
	psyqo::Fragments::SimpleFragment<psyqo::Prim::FastFill> m_clear[2];

	// bump allocator so we're not guessing at runtime how many quads/lines/etc/etc/etc we're gonna have
	BA m_allocators[2];

	// put the stack on the scratchpad to speed up face processing. subdivision needs more than 712 bytes at -Os
	// and -O0, so those builds use a stack in RAM instead. -Og needs more too, but looks the same as -O1 from here, so
	// face-stack.mk defines FACE_LOOP_STACK_IN_RAM for it
#if defined(__OPTIMIZE_SIZE__) || !defined(__OPTIMIZE__) || defined(FACE_LOOP_STACK_IN_RAM)
	psyqo::Stackful<2048> m_faceLoop;
#else
	psyqo::ScratchpadStackful<712>
		m_faceLoop; // minus the corner slots and the face data on the scratch pad (1024 - 280 - 28, rounded down to 8)
#endif

	// used for `IsGameObjectVisible` distance culling
	int32_t m_fogNearDepth = 0;
	int32_t m_fogFarDepth = 0;

	enum FogMode : uint8_t { FOG_OFF, FOG_SIMPLE, FOG_ADVANCED };

	// fog mode the near/far depths were last set for
	FogMode m_appliedFogMode = FOG_OFF;

	// texture page + sprite info
	// TODO: move to bump allocator?
	eastl::array<psyqo::Fragments::SimpleFragment<psyqo::Prim::TPage>, MAX_SPRITE_FRAGMENTS> m_tpages[2];
	eastl::array<psyqo::Fragments::SimpleFragment<psyqo::Prim::Sprite>, MAX_SPRITE_FRAGMENTS> m_sprites[2];
	uint8_t m_currentSpriteFragment = 0;

	// lighting, cached at start of scene
	Lighting* m_lighting = nullptr;

	Renderer(psyqo::GPU& gpuInstance) : m_gpu(gpuInstance) {};
	~Renderer() {};

	psyqo::Vec3 TransformObjectToViewSpace(const psyqo::Vec3& pos, const psyqo::Matrix33& cameraRotationMatrix,
										   const psyqo::Matrix33& finalCameraMatrix);

	void RenderGameObjects(uint32_t deltaTime, const psyqo::Matrix33& cameraRotationMatrix);

	// `normals` has one for each corner, or the light itself if advanced point lights reach the object
	void ProcessMeshQuad(const RendererQuad& quad, const psyqo::GTE::PackedVec3* normals, const FaceData& faceData);
	// the colour for a whole face of a LOD that has one, with lights and fog
	psyqo::Color LODFaceColour(const FaceData& faceData, const psyqo::GTE::PackedVec3& normal, uint32_t ir);

	void ProcessQuadNode(FaceCorner* const* corners, uint8_t subDivisionDepth, const FaceData& faceData);

	void ProcessMeshTri(const RendererTri& tri, const psyqo::GTE::PackedVec3* normals, const FaceData& faceData);
	void ProcessTriNode(FaceCorner* const* corners, uint8_t subDivisionDepth, const FaceData& faceData);

	void RenderBillboards(uint32_t deltaTime, const psyqo::Matrix33& cameraRotationMatrix);
	void RenderParticles(uint32_t deltaTime, const psyqo::Matrix33& cameraRotationMatrix);

	bool IsGameObjectVisible(const psyqo::Vec3& objectPos, const int32_t& boundingSphereRadius);

	psyqo::FixedPoint<> GetFogFactor(uint32_t z);

	void ApplyAmbientToColour(psyqo::Color* colA);
	void ApplyAmbientToColours(psyqo::Color* colA, psyqo::Color* colB, psyqo::Color* colC);
	void ApplyAmbientToColours(psyqo::Color* colA, psyqo::Color* colB, psyqo::Color* colC, psyqo::Color* colD);
	void ApplyFogToColour(psyqo::Color* col, psyqo::FixedPoint<> fogFactor);
	psyqo::Color ApplyFogToColourGTE(psyqo::Color input, uint32_t p = 0);
	psyqo::Color GTEColourLerp(const psyqo::Color& input, uint32_t p = 0);

	void GTESetFarColour(const psyqo::Color& far);
	void SetFogNearFar(psyqo::FixedPoint<> near, psyqo::FixedPoint<> far);
	void ApplyFogMode(void);

  public:
	static void Init(psyqo::GPU& gpuInstance);

	void StartScene(void);
	void VRamUpload(const uint16_t* data, int16_t x, int16_t y, int16_t width, int16_t height);
	// same, written to the gpu by the cpu instead of by dma. for uploads during `prepare`, before the first scene,
	// where a dma upload never completes
	void VRamUploadImmediate(const uint16_t* data, int16_t x, int16_t y, int16_t width, int16_t height);
	// returns the delta time
	// must be called on each scene frame
	// if `deltaTime` is 0 then its recommended to early return
	// and not go any further with your rendering
	uint32_t Process(void);
	void Render(void);
	void Render(uint32_t deltaTime);
	void Clear(psyqo::Color clearColour = Lighting::instance().GetFogColour());
	void RenderSprite(const TimFile* tim, const psyqo::Rect rect, const psyqo::PrimPieces::UVCoords uv);
	void SetActiveCamera(Camera* camera);
	const Camera* ActiveCamera(void) const { return m_activeCamera; }

	void SetFogColour(const psyqo::Color& colour);
	const bool& IsSimpleFogEnabled(void) const { return m_lighting->IsSimpleFogEnabled(); }
	const bool& IsAdvancedFogEnabled(void) const { return m_lighting->IsAdvancedFogEnabled(); }

	static Renderer& Instance() { return *m_instance; }
	psyqo::GPU& GPU() { return m_gpu; }
	// the font built into the engine, always loaded. used by the debug menu, the perf monitor, the built in loading
	// scene, and any text or menu element that has no font of its own
	FontBin* SystemFont() { return &m_systemFont; }

	BA& CurrentBumpAllocator(void) { return m_allocators[m_gpu.getParity()]; }
	// how much of the bump allocator the last finished frame on this buffer used, and the most any frame has used
	uint32_t LastFrameAllocatorBytes(void) const { return m_lastFrameAllocatorBytes; }
	uint32_t PeakAllocatorBytes(void) const { return m_peakAllocatorBytes; }
	OT& CurrentOrderingTable(void) { return m_orderingTables[m_gpu.getParity()]; }
};
