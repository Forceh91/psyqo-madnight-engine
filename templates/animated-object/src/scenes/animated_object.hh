/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: MIT-0
 */

#pragma once

#include <animation/animation.hh>
#include <core/object/gameobject.hh>
#include <render/camera.hh>
#include <ui/hud/gameplay_hud.hh>

#include <psyqo/scene.hh>

class AnimatedObjectScene final : public psyqo::Scene {
	void start(StartReason reason) override;
	void teardown(TearDownReason reason) override;
	void frame() override;

	void SetupInput(void);
	void SwitchToNewCamera(void);
	void UpdateCameraName(void);
	void ProcessInput(uint32_t deltaTime);

	GameplayHUD m_hud = GameplayHUD("Animated Object HUD", {.pos = {0, 0}, .size = {320, 240}});
	TextHUDElement* m_currentCameraName = nullptr;
	TextHUDElement* m_cameraControls = nullptr;
	TextHUDElement* m_animControls = nullptr;

	Camera m_camera;
	uint8_t m_currentCameraMode = CameraMode::FIXED;

	GameObject* m_hero = nullptr;
	psyqo::Vec3 m_heroPos = {0, 0, -0.5_ws};
	// what the camera looks at. `m_heroPos` is at his feet, so this one is higher up
	psyqo::Vec3 m_heroCameraPos = {0, -0.8_ws, -0.5_ws};
	// over his shoulder. if he could move, this would have to move with him
	psyqo::Vec3 m_heroCameraPosFollow = {-0.2_ws, -1.3_ws, -0.5_ws};

	// the animation of the hero. it only plays, it doesn't move him. to walk somewhere you change his position too
	Animation* m_heroAnim = nullptr;
	bool m_isAnimPlaying = false;
};
