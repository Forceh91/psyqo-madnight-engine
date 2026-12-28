/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "hall_scene.hh"

#include "common/hardware/pcsxhw.h"
#include "font/font_renderer.hh"
#include "helpers/world_space.hh"
#include "math/lerp.hh"
#include "math/vector.hh"
#include "madnight.hh"
#include "render/renderer.hh"

#include <EASTL/algorithm.h>
#include <EASTL/fixed_string.h>
#include <EASTL/fixed_vector.h>
#include <psyqo/xprintf.h>

using namespace psyqo::fixed_point_literals;
using namespace psyqo::trig_literals;

namespace {

// the hall is split into pieces, MODELS/HALL00.MB onwards, so the point lights can light
// one end of it and not the other. tools/make_assets.py checks this count
constexpr uint32_t HALL_PIECES = 26;
// a pillar stands against both walls every 4 units (8 m). they are the same mesh, with two
// LODs, see pillar_mesh() in tools/make_assets.py
constexpr uint32_t PILLAR_PAIRS = 5;
constexpr psyqo::FixedPoint<> PILLAR_SPACING = 4.0_ws;
constexpr psyqo::FixedPoint<> PILLAR_X = 1.4_ws;
constexpr psyqo::FixedPoint<> PILLAR_LOD1_DISTANCE = 2.5_ws;
// from here the box is a few pixels wide, and the outline it loses is one of them
constexpr psyqo::FixedPoint<> PILLAR_LOD2_DISTANCE = 6.0_ws;
constexpr const char* HALL_TEXTURE = "TEXTURES/HALL.TIM";
constexpr const char* HERO_MESH = "MODELS/HERO.MB";
constexpr const char* HERO_TEXTURE = "TEXTURES/HERO.TIM";
constexpr const char* SAVE_NAME = "BESLUS-00000TECHDEMO";
constexpr uint32_t SAVE_MAGIC = 0x4f4d4454; // "TDMO"

// one lap of the camera path, in vsyncs
constexpr uint32_t LAP_LENGTH = 2400;

// SPU channels, and how often the creak plays (vsyncs)
constexpr uint8_t MUSIC_CHANNEL = 0;
constexpr uint8_t CREAK_CHANNEL = 1;
constexpr uint32_t CREAK_INTERVAL = 600;

// the hall runs along +Z from 0 to 24 units (48 m), see tools/make_assets.py
constexpr psyqo::FixedPoint<> HERO_START_Z = 2.0_ws;
// the hero's position along the hall is kept in fractions of a raw unit (m_heroZ), so it can
// walk at speeds that are not a whole number of raw units per vsync. 1 m is 64 raw units
// (0.5_ws), so whole units only give 0.94 m/s steps and anything under that rounds to 0.
// sixteenths give 0.06 m/s steps
constexpr int32_t HERO_SUBUNITS = 16;
constexpr int32_t HERO_SPEED = 24; // HERO_SUBUNITS per vsync: 1.5 raw units, about 1.4 m/s

// the bench walks the hero into the right wall from here, see CheckWall(). the brick face
// is at x = 1.5, and the wall's box reaches 32 raw units (the exporter's minimum half
// thickness) in front of it
constexpr psyqo::Vec3 WALL_TEST_START = {0, 0, 5.0_ws};
constexpr int32_t WALL_TEST_FACE = (1.25_ws).value;

constexpr psyqo::Color FOG_COLOUR = {.r = 92, .g = 96, .b = 100};
constexpr psyqo::Color AMBIENT = {.r = 100, .g = 96, .b = 92};

// a warm light over the embers, a little above the emitter so it reaches the floor too
constexpr psyqo::Vec3 EMBER_LIGHT_POS = {-1.0_ws, -0.4_ws, 6.0_ws};
constexpr psyqo::FixedPoint<> EMBER_LIGHT_RADIUS = 3.0_ws;
constexpr psyqo::Color EMBER_LIGHT_COLOUR = {.r = 255, .g = 140, .b = 48};

// labels in the world. the embers' one sits on the far side of the hero's path, so the hero
// walks in front of it, and the hero's one goes off into the distance with it
constexpr psyqo::Vec3 EMBER_LABEL_POS = {-1.0_ws, -0.75_ws, 6.0_ws};
// the text hangs down from here, so this is high enough to keep it clear of his head
constexpr psyqo::FixedPoint<> HERO_LABEL_Y = -1.4_ws;
// in pixels. the system font is hard to read any smaller
constexpr uint8_t LABEL_MIN_LINE_HEIGHT = 12;

// a cold lantern under the ceiling that travels the hall and back once a lap
constexpr psyqo::FixedPoint<> LANTERN_NEAR_Z = 2.0_ws;
constexpr psyqo::FixedPoint<> LANTERN_FAR_Z = 22.0_ws;
constexpr psyqo::Vec3 LANTERN_START = {0.4_ws, -1.2_ws, LANTERN_NEAR_Z};
constexpr psyqo::FixedPoint<> LANTERN_RADIUS = 4.5_ws;
constexpr psyqo::Color LANTERN_COLOUR = {.r = 110, .g = 170, .b = 255};

} // namespace

void HallScene::start(StartReason reason) {
	Lighting::instance().EnableAdvancedFog();
	Lighting::instance().SetAmbientColour(AMBIENT);
	Renderer::Instance().SetFogColour(FOG_COLOUR);
	Renderer::Instance().StartScene();
	Renderer::Instance().SetActiveCamera(&m_camera);

	g_madnightEngine.m_input.setOnEvent([this](auto event) {
		if (event.type == psyqo::AdvancedPad::Event::ButtonReleased &&
			event.button == psyqo::AdvancedPad::Button::Start) {
			m_menu.Enable();
		}
	});

	if (reason == StartReason::Create) {
		// a fixed seed, so every run spawns the same particles
		g_madnightEngine.m_rand.seed(0x7ec4de30);
		CreateWorld();
		CreateMenu();
		StartSound();
		LoadStats();
	}
}

void HallScene::teardown(TearDownReason reason) {
	g_madnightEngine.m_input.setOnEvent(nullptr);
	g_madnightEngine.m_soundManager.SilenceChannels((1 << MUSIC_CHANNEL) | (1 << CREAK_CHANNEL));
	// lights belong to Lighting, not the scene, so they would outlive it
	Lighting::instance().DestroyAllPointLights();
	m_emberLight = nullptr;
	m_lantern = nullptr;
}

void HallScene::StartSound(void) {
	auto& sound = g_madnightEngine.m_soundManager;
	VagEntry* music = sound.IsVAGLoaded("SFX/FCNTNA.VAG");
	VagEntry* creak = sound.IsVAGLoaded("SFX/AMBIENT_CREAK.VAG");
	printf("TECHDEMO vag music=%s creak=%s\n", music ? "ok" : "missing", creak ? "ok" : "missing");
	// FCNTNA.VAG carries its own loop flags, so the SPU repeats it without help
	if (music) {
		sound.PlayVAGFile(music, MUSIC_CHANNEL, sound.CreatePlaybackConfig(music, 0x1800));
	}
}

void HallScene::UpdateSound(uint32_t deltaTime) {
	m_creakTimer += deltaTime;
	if (m_creakTimer < CREAK_INTERVAL) {
		return;
	}
	m_creakTimer -= CREAK_INTERVAL;
	auto& sound = g_madnightEngine.m_soundManager;
	VagEntry* creak = sound.IsVAGLoaded("SFX/AMBIENT_CREAK.VAG");
	if (creak) {
		sound.PlayVAGFile(creak, CREAK_CHANNEL, sound.CreatePlaybackConfig(creak, 0x2800), true);
	}
}

void HallScene::CreateWorld(void) {
	auto& objects = g_madnightEngine.m_gameObjectManager;

	// every piece sits at the origin with its place in the hall baked into the mesh
	for (uint32_t i = 0; i < HALL_PIECES; i++) {
		eastl::fixed_string<char, 20> name, mesh;
		name.sprintf("hall%02u", i);
		mesh.sprintf("MODELS/HALL%02u.MB", i);
		auto* piece = objects.CreateGameObject(name, {0, 0, 0}, {0, 0, 0}, GameObjectTag::ENVIRONMENT);
		if (piece) {
			piece->SetMesh(mesh);
			piece->SetTexture(HALL_TEXTURE);
		}
	}

	// the mesh is made for the left wall, so the ones on the right are turned round
	for (uint32_t i = 0; i < PILLAR_PAIRS * 2; i++) {
		const bool isLeft = i % 2 == 0;
		eastl::fixed_string<char, 20> name;
		name.sprintf("pillar%02u", i);
		auto* pillar =
			objects.CreateGameObject(name, {isLeft ? -PILLAR_X : PILLAR_X, 0, PILLAR_SPACING * int32_t(i / 2 + 1)},
									 {0, isLeft ? 0.0_pi : 1.0_pi, 0}, GameObjectTag::ENVIRONMENT);
		if (pillar) {
			// `SetMesh` clears the LODs, so it comes first
			pillar->SetMesh("MODELS/PILLAR0.MB");
			pillar->SetTexture(HALL_TEXTURE);
			pillar->SetLOD("MODELS/PILLAR1.MB", PILLAR_LOD1_DISTANCE);
			pillar->SetLOD("MODELS/PILLAR2.MB", PILLAR_LOD2_DISTANCE);
		}
	}

	auto& lighting = Lighting::instance();
	lighting.CreatePointLight(EMBER_LIGHT_POS, EMBER_LIGHT_RADIUS, EMBER_LIGHT_COLOUR, &m_emberLight);
	lighting.CreatePointLight(LANTERN_START, LANTERN_RADIUS, LANTERN_COLOUR, &m_lantern);

	m_heroZ = HERO_START_Z.value * HERO_SUBUNITS;
	m_hero = objects.CreateGameObject("hero", {0, 0, HERO_START_Z}, {0, 0, 0}, GameObjectTag::INTERACTABLE);
	if (m_hero) {
		m_hero->SetMesh(HERO_MESH);
		m_hero->SetTexture(HERO_TEXTURE);
		m_hero->SetRenderFlag(RF_QUICK_ADVANCED_FOG);

		MeshBin* mesh = nullptr;
		g_madnightEngine.m_meshManager.GetMeshFromName(HERO_MESH, &mesh);
		auto* walk = g_madnightEngine.m_animationManager.GetAnimationFromName("walk");
		if (mesh && mesh->skeleton && walk) {
			g_madnightEngine.m_skeletonController.SetAnimation(mesh->skeleton, walk);
		}
	}

	// the hero turns round when it walks into one of these
	m_nearTrigger = objects.CreateGameObject("near_end", {0, -0.5_ws, 1.0_ws}, {0, 0, 0}, GameObjectTag::INTERACTABLE);
	if (m_nearTrigger) {
		m_nearTrigger->SetAsTrigger({3.0_ws, 1.0_ws, 0.5_ws});
	}
	m_farTrigger = objects.CreateGameObject("far_end", {0, -0.5_ws, 21.0_ws}, {0, 0, 0}, GameObjectTag::INTERACTABLE);
	if (m_farTrigger) {
		m_farTrigger->SetAsTrigger({3.0_ws, 1.0_ws, 0.5_ws});
	}

	auto& emitters = g_madnightEngine.m_particleEmitterManager;

	// embers rising off the floor by the left wall
	m_embers = emitters.CreateParticleEmitter("embers", {-1.0_ws, -0.1_ws, 6.0_ws}, 0.12_ws, 12, 2);
	if (m_embers) {
		m_embers->SetParticles2D(true);
		m_embers->SetParticleSize({0.16_ws, 0.16_ws}, {0.05_ws, 0.05_ws});
		m_embers->SetParticleColour({255, 170, 60}, {120, 30, 16});
		m_embers->SetParticleVelocity({0, -0.35_ws, 0}, {0.05_ws, -0.1_ws, 0});
		m_embers->Start();
	}

	// warm dust drifting down through the middle of the hall, where the hero walks
	m_dust = emitters.CreateParticleEmitter("dust", {0, -1.4_ws, 9.0_ws}, 1.0_ws, 20, 3);
	if (m_dust) {
		m_dust->SetParticles2D(true);
		m_dust->SetParticleSize({0.1_ws, 0.1_ws});
		m_dust->SetParticleColour({230, 190, 120}, {140, 100, 60});
		m_dust->SetParticleVelocity({0, 0.55_ws, 0});
		m_dust->SetSpawnInsideRadius(true);
		m_dust->SetParticleVelocitySpread({0.15_ws, 0.1_ws, 0.15_ws});
		m_dust->Start();
	}

	m_camera.SetFixed();

	m_costText = m_hud.AddTextHUDElement(TextHUDElement("cost", {.pos = {8, 200}, .size = {300, 12}}));
	m_lapText = m_hud.AddTextHUDElement(TextHUDElement("lap", {.pos = {8, 212}, .size = {300, 12}}));
	m_cardText = m_hud.AddTextHUDElement(TextHUDElement("card", {.pos = {8, 224}, .size = {300, 12}}));
	m_lapText->SetDisplayText("first lap");
}

void HallScene::CreateMenu(void) {
	m_menu.AddTextHUDElement(TextHUDElement("title", {.pos = {0, 0}, .size = {140, 12}}))->SetDisplayText("PAUSED");

	m_fogItem = m_menu.AddMenuItem("fog", "Hero fog: quick", {.pos = {0, 20}, .size = {140, 12}});
	m_fogItem->SetOnConfirm([this]() {
		m_quickFog = !m_quickFog;
		if (m_quickFog) {
			m_hero->SetRenderFlag(RF_QUICK_ADVANCED_FOG);
		} else {
			m_hero->ClearRenderFlag(RF_QUICK_ADVANCED_FOG);
		}
		m_fogItem->SetText(m_quickFog ? "Hero fog: quick" : "Hero fog: per face");
	});

	m_saveItem = m_menu.AddMenuItem("save", "Save last lap", {.pos = {0, 36}, .size = {140, 12}});
	m_saveItem->SetOnConfirm([this]() { m_saveRequested = true; });

	m_menu.AddMenuItem("resume", "Resume", {.pos = {0, 52}, .size = {140, 12}})->SetOnConfirm([this]() {
		m_menu.Disable();
	});

	// the card is written from the menu's frame, not from inside the button callback
	m_menu.SetOnFrame([this](uint32_t) { SaveStats(); });

	// a plain two-colour icon for the BIOS memory card screen
	m_icon.frameCount = 1;
	m_icon.clut[1] = 0x3d08; // dim blue
	m_icon.clut[2] = 0x7fff;
	for (int i = 0; i < 128; i++) {
		int y = i / 8, x = (i % 8) * 2;
		uint8_t lo = (y > 3 && y < 12 && x > 3 && x < 12) ? 2 : 1;
		uint8_t hi = (y > 3 && y < 12 && x + 1 > 3 && x + 1 < 12) ? 2 : 1;
		m_icon.pixels[0][i] = lo | (hi << 4);
	}
}

void HallScene::UpdateHero(uint32_t deltaTime) {
	if (!m_hero) {
		return;
	}

	m_heroZ += HERO_SPEED * m_heroDirection * int32_t(deltaTime);
	auto pos = m_hero->pos();
	pos.z.value = m_heroZ / HERO_SUBUNITS;
	m_hero->SetPosition(pos);
	if (auto hits = CollideHero()) {
		m_lapHits += hits;
		m_heroZ = m_hero->pos().z.value * HERO_SUBUNITS;
	}

	// turn round at whichever end it is walking towards
	auto* end = m_heroDirection > 0 ? m_farTrigger : m_nearTrigger;
	CollisionTest result;
	if (end && g_madnightEngine.m_collisionHelper.IsSATCollision(m_hero->obb(), end->obb(), &result)) {
		m_heroDirection = -m_heroDirection;
		// the mesh faces +Z
		m_hero->SetRotation(0, m_heroDirection > 0 ? 0.0_pi : 1.0_pi, 0);
	}
}

// pushes the hero out of every hall wall it overlaps, which leaves it sliding along them.
// returns how many it hit
uint32_t HallScene::CollideHero(void) {
	auto& colbins = g_madnightEngine.m_colbinManager;
	auto* colbin = colbins.Colbin();
	if (!m_hero || !colbin->gridCells) {
		return 0;
	}

	// the walls are bucketed into a grid of cells on X and Z, so only the cells under the
	// hero need testing. first find how far the hero's box reaches from its centre along
	// world X and world Z. the box can be turned, so that is not simply halfExtents.x and
	// halfExtents.z: each of the box's three axes adds |axis.x| * its half extent to the
	// X reach (and |axis.z| * half to the Z reach). unturned, that collapses to
	// halfExtents.x and halfExtents.z; turned 45 degrees on Y, both reaches grow
	const auto& grid = colbin->gridHeader;
	const OBB& box = m_hero->obb();
	int32_t reach[2] = {}; // [0] = X, [1] = Z, in raw units
	for (int i = 0; i < 3; i++) {
		auto half = i == 0 ? box.halfExtents.x : i == 1 ? box.halfExtents.y : box.halfExtents.z;
		reach[0] += (box.axes[i].x.abs() * half).value;
		reach[1] += (box.axes[i].z.abs() * half).value;
	}
	// world position -> cell index, the same mapping the exporter used to fill the cells:
	// floor((position - origin) / cellSize), clamped to the grid. offset is the position
	// minus the grid origin. keep it all signed: dividing a negative int32_t by the
	// uint32_t cellSize would convert it to unsigned and give a huge index. a hero outside
	// the grid reads the cells along its edge
	auto cell = [&grid](int32_t offset, int32_t count) {
		int32_t index = offset < 0 ? 0 : offset / int32_t(grid.cellSize);
		return index < count ? index : count - 1;
	};
	int32_t x0 = cell(box.center.x.value - reach[0] - grid.originX, grid.gridWidth);
	int32_t x1 = cell(box.center.x.value + reach[0] - grid.originX, grid.gridWidth);
	int32_t z0 = cell(box.center.z.value - reach[1] - grid.originZ, grid.gridHeight);
	int32_t z1 = cell(box.center.z.value + reach[1] - grid.originZ, grid.gridHeight);
	// x0..x1 and z0..z1 are now the block of cells the box touches, usually just one

	// collect the walls listed in those cells. a wall that crosses cells is listed in each
	// of them, so skip any index already collected, or it would be pushed out of twice.
	// cells are stored X-major, one column of gridHeight cells per X
	eastl::fixed_vector<uint16_t, 16> nearby;
	for (int32_t x = x0; x <= x1; x++) {
		for (int32_t z = z0; z <= z1; z++) {
			const auto& gridCell = colbin->gridCells[x * grid.gridHeight + z];
			for (int i = 0; i < gridCell.count; i++) {
				if (eastl::find(nearby.begin(), nearby.end(), gridCell.indices[i]) == nearby.end()) {
					nearby.push_back(gridCell.indices[i]);
				}
			}
		}
	}

	uint32_t hits = 0;
	auto walls = colbins.walls();
	for (auto index : nearby) {
		CollisionTest result;
		if (!g_madnightEngine.m_collisionHelper.IsSATCollision(m_hero->obb(), walls[index], &result)) {
			continue;
		}
		// out along the contact normal only, so the rest of the move carries on along the wall
		m_hero->SetPosition(m_hero->pos() + result.mtv);
		hits++;
	}
	return hits;
}

// walks the hero diagonally into the right wall, then along it, and checks that the wall
// stopped it at its face while it kept sliding down the hall
void HallScene::CheckWall(void) {
	if (!m_hero) {
		return;
	}
	auto saved = m_hero->pos();
	m_hero->SetPosition(WALL_TEST_START);

	constexpr int32_t intoWall = 100, alongWall = 40;
	uint32_t hits = 0;
	for (int32_t i = 0; i < intoWall + alongWall; i++) {
		auto pos = m_hero->pos();
		pos.x.value += i < intoWall ? 2 : 0;
		pos.z.value += 1;
		m_hero->SetPosition(pos);
		hits += CollideHero();
	}

	const OBB& box = m_hero->obb();
	int32_t face = box.center.x.value + box.halfExtents.x.value;
	int32_t z = m_hero->pos().z.value;
	int32_t slid = z - WALL_TEST_START.z.value;
	bool stopped = face <= WALL_TEST_FACE && face >= WALL_TEST_FACE - 1;
	bool ok = stopped && slid == intoWall + alongWall && hits > 0 && m_lapHits == 0;
	printf("TECHDEMO wall=%s face=%d expected=%d slid=%d hits=%u lap_hits=%u\n", ok ? "ok" : "FAIL", face,
		   WALL_TEST_FACE, slid, hits, m_lapHits);

	m_hero->SetPosition(saved);
}

// the lantern runs down the hall for the first half of the lap and back for the second,
// keyed to the lap time like the camera so every lap lights the same frames the same way
void HallScene::UpdateLantern(void) {
	if (!m_lantern) {
		return;
	}
	constexpr uint32_t half = LAP_LENGTH / 2;
	uint32_t t = m_lapTime < half ? m_lapTime : LAP_LENGTH - m_lapTime;
	auto along = psyqo::FixedPoint<>(int32_t((t << 12) / half), psyqo::FixedPoint<>::RAW);
	m_lantern->pos.z = Lerp(LANTERN_NEAR_Z, LANTERN_FAR_Z, along);
}

void HallScene::UpdateCamera(void) {
	// first half: stand at the near end and watch the hero walk off into the fog and turn.
	// second half: dolly down the hall towards it, crossing from one side to the other
	static constexpr psyqo::Vec3 standPos = {0.9_ws, -0.8_ws, 0.6_ws};
	static constexpr psyqo::Vec3 dollyEnd = {-0.9_ws, -0.9_ws, 12.0_ws};
	constexpr uint32_t half = LAP_LENGTH / 2;

	psyqo::Vec3 camPos = standPos;
	if (m_lapTime >= half) {
		camPos = Lerp(standPos, dollyEnd, psyqo::FixedPoint<>(int32_t(((m_lapTime - half) << 12) / half), psyqo::FixedPoint<>::RAW));
	}
	m_camera.SetPosition(camPos);

	psyqo::Vec3 target = m_hero ? m_hero->pos() : psyqo::Vec3{0, 0, 4.0_ws};
	target.y = -0.6_ws;

	m_camera.LookAt(&target);
}

// goes through the ordering table with the rest of the world, so call it before Render
void HallScene::DrawLabels(void) {
	FontRenderer label(Renderer::Instance().SystemFont(), TextAlignment::CENTRE);
	label.ScaleWithDistance(LABEL_MIN_LINE_HEIGHT);
	label.PrintWorld("Embers", EMBER_LABEL_POS, {255, 180, 90});

	if (m_hero) {
		auto pos = m_hero->pos();
		pos.y = HERO_LABEL_Y;
		label.PrintWorld("Hero", pos, COLOUR_WHITE);
	}
}

void HallScene::EndLap(void) {
	m_lap.magic = SAVE_MAGIC;
	m_lap.laps = m_lastLap.laps + 1;
	m_lastLap = m_lap;

	uint32_t avg = m_lap.frames ? m_lap.vsyncs * 100 / m_lap.frames : 0;
	printf("TECHDEMO lap=%u frames=%u vsyncs=%u avg_x100=%u worst=%u\n", m_lap.laps, m_lap.frames, m_lap.vsyncs, avg,
		   m_lap.worstFrame);

	eastl::fixed_string<char, 48> text;
	text.sprintf("lap %u: %u.%02u vsyncs/frame, worst %u", m_lap.laps, avg / 100, avg % 100, m_lap.worstFrame);
	m_lapText->SetDisplayText(text);

	m_lap = {};
	m_lapTime = 0;
	m_heroZ = HERO_START_Z.value * HERO_SUBUNITS;
	m_heroDirection = 1;
	if (m_hero) {
		m_hero->SetRotation(0, 0, 0);
	}

#ifdef TECHDEMO_BENCH
	CheckWall();
	m_saveRequested = true;
#endif
	m_lapHits = 0;
}

void HallScene::LoadStats(void) {
	auto& card = g_madnightEngine.m_memoryCardHelper;
	if (!(card.GetCardsInPorts() & CardPort::Port0)) {
		printf("TECHDEMO load=none laps=0\n");
		return;
	}

	m_loaded = {};
	card.ReadFile(psyqo::MemoryCard::Port::Port0, SAVE_NAME, &m_loaded, sizeof(m_loaded), &m_loadedLen,
				  [this](auto error) {
					  bool found = error == psyqo::MemoryCard::Error::OK && m_loadedLen >= sizeof(m_loaded) &&
								   m_loaded.magic == SAVE_MAGIC;
					  if (!found) {
						  printf("TECHDEMO load=none laps=0\n");
						  return;
					  }
					  printf("TECHDEMO load=found laps=%u\n", m_loaded.laps);
					  uint32_t avg = m_loaded.frames ? m_loaded.vsyncs * 100 / m_loaded.frames : 0;
					  eastl::fixed_string<char, 48> text;
					  text.sprintf("card: lap %u, %u.%02u vsyncs/frame, worst %u", m_loaded.laps, avg / 100, avg % 100,
								   m_loaded.worstFrame);
					  m_cardText->SetDisplayText(text);
				  });
}

void HallScene::SaveStats(void) {
	if (!m_saveRequested || m_saveInFlight) {
		return;
	}
	m_saveRequested = false;

	auto& card = g_madnightEngine.m_memoryCardHelper;
	if (!(card.GetCardsInPorts() & CardPort::Port0)) {
		m_cardText->SetDisplayText("no memory card in slot 1");
		printf("TECHDEMO card=none\n");
#ifdef TECHDEMO_BENCH
		pcsx_exit(1);
#endif
		return;
	}

	m_saveInFlight = true;
	m_saveBuffer = m_lastLap;
	m_cardText->SetDisplayText("saving...");
	card.WriteFile(psyqo::MemoryCard::Port::Port0, SAVE_NAME, "MADNIGHT TECH DEMO", m_icon, &m_saveBuffer,
				   sizeof(m_saveBuffer), [this, &card](auto error) {
					  if (error != psyqo::MemoryCard::Error::OK) {
						  m_saveInFlight = false;
						  m_cardText->SetDisplayText("save failed");
						  printf("TECHDEMO card=write-failed error=%d\n", int(error));
#ifdef TECHDEMO_BENCH
						  pcsx_exit(1);
#endif
						  return;
					  }
					  // read it back, so the save is checked and not just sent
					  m_readBack = {};
					  card.ReadFile(psyqo::MemoryCard::Port::Port0, SAVE_NAME, &m_readBack, sizeof(m_readBack),
									&m_readBackLen, [this](auto error) {
									   m_saveInFlight = false;
									   bool match = error == psyqo::MemoryCard::Error::OK &&
													m_readBackLen >= sizeof(m_readBack) &&
													__builtin_memcmp(&m_readBack, &m_saveBuffer, sizeof(m_readBack)) == 0;
									   m_cardText->SetDisplayText(match ? "saved to slot 1" : "save did not read back");
									   printf("TECHDEMO card=%s laps=%u\n", match ? "ok" : "mismatch", m_readBack.laps);
#ifdef TECHDEMO_BENCH
									   pcsx_exit(match ? 0 : 1);
#endif
								   });
				  });
}

void HallScene::frame() {
	auto& renderer = Renderer::Instance();
	uint32_t deltaTime = renderer.Process();
	if (deltaTime == 0) {
		return;
	}

	m_lapTime += deltaTime;
	m_lap.frames++;
	m_lap.vsyncs += deltaTime;
	if (deltaTime > m_lap.worstFrame) {
		m_lap.worstFrame = deltaTime;
	}

	UpdateHero(deltaTime);
	UpdateLantern();
	UpdateCamera();
	UpdateSound(deltaTime);
	m_camera.Process(deltaTime);
	if (m_embers) {
		m_embers->Process(deltaTime);
	}
	if (m_dust) {
		m_dust->Process(deltaTime);
	}

	DrawLabels();
	renderer.Render(deltaTime);

	eastl::fixed_string<char, 48> text;
	text.sprintf("this frame: %u vsync%s", deltaTime, deltaTime == 1 ? "" : "s");
	m_costText->SetDisplayText(text);
	m_hud.Render();
	g_madnightEngine.m_perfMonitor.Render(deltaTime);

	SaveStats();

	if (m_lapTime >= LAP_LENGTH) {
		EndLap();
	}
}
