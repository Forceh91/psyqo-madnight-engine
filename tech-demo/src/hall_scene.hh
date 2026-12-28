/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "core/object/gameobject.hh"
#include "core/particles/particle_emitter.hh"
#include "render/camera.hh"
#include "render/lighting.hh"
#include "ui/hud/gameplay_hud.hh"
#include "ui/menu/menu.hh"

#include <psyqo/memory-card-filesystem.hh>
#include <psyqo/scene.hh>

/*
 * one scene that uses as much of the engine as it can at once: a dim hall under
 * advanced fog, pillars with LODs, a skinned character walking through it with quick advanced fog,
 * two particle emitters, two point lights (one over the embers, one travelling the
 * hall), text labels in the world, trigger volumes, collision against the hall's walls, a pause
 * menu and a memory card save.
 *
 * the camera runs on a fixed path keyed to elapsed vsyncs, so every lap draws the
 * same frames, and the HUD shows how many vsyncs each frame took. built with
 * TECHDEMO_BENCH defined it runs one lap, prints the numbers, saves them to the
 * memory card, reads them back and exits the emulator. after the lap it also walks the
 * hero into a wall and prints whether the wall stopped it.
 */
class HallScene final : public psyqo::Scene {
  public:
	// what goes on the memory card, and what the bench prints
	struct LapStats {
		uint32_t magic;
		uint32_t laps;
		uint32_t frames;
		uint32_t vsyncs;
		uint32_t worstFrame;
	};

  private:
	void start(StartReason reason) override;
	void teardown(TearDownReason reason) override;
	void frame() override;

	void CreateWorld(void);
	void CreateMenu(void);
	void UpdateHero(uint32_t deltaTime);
	uint32_t CollideHero(void);
	void CheckWall(void);
	void UpdateLantern(void);
	void UpdateCamera(void);
	void DrawLabels(void);
	void EndLap(void);
	void LoadStats(void);
	void SaveStats(void);
	void StartSound(void);
	void UpdateSound(uint32_t deltaTime);

	Camera m_camera;
	GameObject* m_hero = nullptr;
	GameObject* m_nearTrigger = nullptr;
	GameObject* m_farTrigger = nullptr;
	ParticleEmitter* m_embers = nullptr;
	ParticleEmitter* m_dust = nullptr;
	PointLight* m_emberLight = nullptr;
	PointLight* m_lantern = nullptr;

	// hero position along the hall in 1/HERO_SUBUNITS of a raw unit, see HERO_SPEED
	int32_t m_heroZ = 0;
	int8_t m_heroDirection = 1;
	uint32_t m_lapHits = 0; // walls the hero touched this lap, the path should touch none

	uint32_t m_lapTime = 0; // vsyncs into the current lap
	uint32_t m_creakTimer = 0; // vsyncs since the last ambient creak
	LapStats m_lap = {};	// the lap being run
	LapStats m_lastLap = {};
	bool m_quickFog = true;

	GameplayHUD m_hud = GameplayHUD("Tech demo HUD", {.pos = {0, 0}, .size = {320, 240}});
	TextHUDElement* m_costText = nullptr;
	TextHUDElement* m_lapText = nullptr;
	TextHUDElement* m_cardText = nullptr;

	Menu m_menu = Menu("Pause", {.pos = {100, 80}, .size = {140, 80}});
	MenuItem* m_fogItem = nullptr;
	MenuItem* m_saveItem = nullptr;

	// the save runs from frame(), never from a button callback
	bool m_saveRequested = false;
	bool m_saveInFlight = false;
	LapStats m_saveBuffer = {};
	LapStats m_readBack = {};
	LapStats m_loaded = {}; // what the card held when the scene started
	uint32_t m_loadedLen = 0;
	uint32_t m_readBackLen = 0;
	psyqo::MemoryCardFileSystem::Icon m_icon = {};
};
