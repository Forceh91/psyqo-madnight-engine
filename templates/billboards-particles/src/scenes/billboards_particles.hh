/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: MIT-0
 */

#pragma once

#include <core/billboard/billboard.hh>
#include <core/particles/particle_emitter.hh>
#include <render/camera.hh>
#include <ui/hud/gameplay_hud.hh>

#include <psyqo/scene.hh>

class BillboardsParticlesScene final : public psyqo::Scene {
	void start(StartReason reason) override;
	void teardown(TearDownReason reason) override;
	void frame() override;

	void SetupInput(void);
	void SwitchToNewCamera(void);
	void UpdateCameraName(void);
	void ProcessInput(uint32_t deltaTime);

	GameplayHUD m_hud = GameplayHUD("Billboards Particles HUD", {.pos = {0, 0}, .size = {320, 240}});
	TextHUDElement* m_currentCameraName = nullptr;
	TextHUDElement* m_cameraControls = nullptr;

	Camera m_camera;
	uint8_t m_currentCameraMode = CameraMode::FIXED;

	ParticleEmitter* m_fire = nullptr;
	ParticleEmitter* m_snow = nullptr;
	Billboard* m_billboard = nullptr;

	// the ground is at 0, so the fire starts right on it
	psyqo::Vec3 m_firePos = {0, 0, -0.5_ws};
	// what the cameras look at. looking at `m_firePos` would point them at the ground, so this is a bit above it
	psyqo::Vec3 m_lookPos = {0, -0.35_ws, -0.5_ws};
	// the position of a billboard is its middle, so this is half its height up to have it stand on the ground
	psyqo::Vec3 m_billboardPos = {-0.55_ws, -0.25_ws, -0.5_ws};
	// the snow starts 4 metres up, and gets close to the ground before it disappears
	psyqo::Vec3 m_snowPos = {0, -2.0_ws, -0.5_ws};
};
