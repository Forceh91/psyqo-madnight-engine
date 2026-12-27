/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: MIT-0
 */

#include "game_object.hh"
#include "game.hh"
#include "render/camera.hh"

#include <madnight.hh>
#include <render/renderer.hh>

static constexpr psyqo::FixedPoint<> CAMERA_Y_POS = -0.8_ws;
static constexpr psyqo::Vec3 CAMERA_POSITIONS[3] = {
	{0, CAMERA_Y_POS, 0.5_ws},		  // fixed
	{0, CAMERA_Y_POS, 0.5_ws},		  // follow
	{-0.25_ws, CAMERA_Y_POS, 0.5_ws}, // free
};

void GameObjectScene::start(StartReason reason) {
	auto& instance = Renderer::Instance();

	instance.StartScene();

	// avoid duplicating everything that was already here, this runs again when something on top of this scene closes,
	// a pause menu for example
	if (reason != StartReason::Create) {
		m_hud.Enable();
		return;
	}

	m_hero = g_madnightEngine.m_gameObjectManager.CreateGameObject("HERO", m_heroPos, {0, 0, 0});
	m_hero->SetMesh("MODELS/HERO.MB");
	m_hero->SetTexture("TEXTURES/HERO.TIM");

	// give this scene input handling
	SetupInput();

	// create the camera and tell the renderer about it
	m_camera = new Camera();
	m_camera->SetFixed(CAMERA_POSITIONS[m_currentCameraMode]);
	m_camera->SetAngle({0, 0, 0});

	m_camera->LookAt(&m_heroCameraPos);
	instance.SetActiveCamera(m_camera);

	m_currentCameraName = m_hud.AddTextHUDElement(TextHUDElement("CAMERA", {.pos{10, 200}}));

	m_cameraControls = m_hud.AddTextHUDElement(TextHUDElement("CAMERA", {.pos{10, 220}}));
	m_cameraControls->SetDisplayText("select: change cam, d-pad/analog: move cam");

	m_hud.Enable();
}

void GameObjectScene::teardown(TearDownReason reason) { g_madnightEngine.m_input.setOnEvent(nullptr); }

void GameObjectScene::frame(void) {
	auto& renderInstance = Renderer::Instance();
	// has to come before any text or sprites. it returns how many frames have passed, 0 means this one is already done
	auto deltaTime = renderInstance.Process();
	if (deltaTime == 0) {
		return;
	}

	UpdateCameraName();

	// process controller inputs
	ProcessInput(deltaTime);

	// process any camera movement
	m_camera->Process(deltaTime);

	// now tell the renderer to render our game objects
	renderInstance.Render();

	// always last, so it goes on top
	m_hud.Render();
}

void GameObjectScene::SetupInput(void) {
	g_madnightEngine.m_input.setOnEvent([&](auto event) {
		if (event.type != psyqo::AdvancedPad::Event::ButtonReleased) {
			return;
		}

		// cycle camera modes when we press select button
		if (event.button == psyqo::AdvancedPad::Button::Select) {
			m_currentCameraMode =
				m_currentCameraMode < CameraMode::FREE_LOOK ? m_currentCameraMode + 1 : CameraMode::FIXED;

			SwitchToNewCamera();
		}
	});
}

void GameObjectScene::ProcessInput(uint32_t deltaTime) {
	if (m_currentCameraMode == CameraMode::FIXED) {
		return;
	}

	const auto pad1 = psyqo::AdvancedPad::Pad::Pad1a;
	auto rotationX = 0, rotationY = 0;
	auto rotationSpeed = 0.005_pi;

	// analog stick right can be used for full camera control
	if (g_madnightEngine.m_input.hasAnalog(pad1)) {
		auto rightStickX = g_madnightEngine.m_controllerHelper.GetNormalizedAnalogStickInput(
			pad1, g_madnightEngine.m_controllerHelper.AnalogStickIndex::RightStickX);
		auto rightStickY = g_madnightEngine.m_controllerHelper.GetNormalizedAnalogStickInput(
			pad1, g_madnightEngine.m_controllerHelper.AnalogStickIndex::RightStickY);

		// up/down on it will orbit around the position top to bottom
		if (rightStickY < -ANALOG_STICK_DEADZONE || rightStickY > ANALOG_STICK_DEADZONE) {
			rotationX = rightStickY;
		}

		// left/right on it will orbit around the position left to right
		if (rightStickX < -ANALOG_STICK_DEADZONE || rightStickX > ANALOG_STICK_DEADZONE) {
			rotationY = rightStickX;
		}
	} else {
		// the d-pad becomes the camera movement
		if (g_madnightEngine.m_input.isButtonPressed(pad1, psyqo::AdvancedPad::Left)) {
			rotationY = -ANALOG_STICK_MAX_INPUT;
		}

		if (g_madnightEngine.m_input.isButtonPressed(pad1, psyqo::AdvancedPad::Right)) {
			rotationY = ANALOG_STICK_MAX_INPUT;
		}

		if (g_madnightEngine.m_input.isButtonPressed(pad1, psyqo::AdvancedPad::Up)) {
			rotationX = ANALOG_STICK_MAX_INPUT;
		}

		if (g_madnightEngine.m_input.isButtonPressed(pad1, psyqo::AdvancedPad::Down)) {
			rotationX = -ANALOG_STICK_MAX_INPUT;
		}
	}

	if (m_currentCameraMode != CameraMode::FOLLOW) {
		auto camRotation = m_camera->angle();
		auto deltaRotationX = camRotation->x + (rotationX >> 5) * rotationSpeed * deltaTime;
		m_camera->SetAngle(eastl::clamp(deltaRotationX, -0.3_pi, 0.3_pi),
						   camRotation->y + (rotationY >> 5) * rotationSpeed * deltaTime, camRotation->z);
	} else {
		auto camRotation = m_camera->OrbitAngle();
		auto deltaRotationX = camRotation.x + (rotationX >> 5) * rotationSpeed * deltaTime;
		m_camera->SetOrbitAngle(
			{deltaRotationX, camRotation.y + (rotationY >> 5) * rotationSpeed * deltaTime, camRotation.z});
	}
}

void GameObjectScene::SwitchToNewCamera(void) {
	m_camera->SetAngle({0, 0, 0});
	m_camera->SetOrbitAngle({0, 0, 0});

	switch (m_currentCameraMode) {
	case CameraMode::FIXED: {
		m_camera->SetFixed(CAMERA_POSITIONS[m_currentCameraMode]);
		m_camera->LookAt(&m_heroCameraPos);
	} break;

	case CameraMode::FOLLOW: { // follow auto looks at the target
		m_camera->SetFollow(&m_heroCameraPosFollow, 1.0_ws);
	} break;

	case CameraMode::FREE_LOOK: {
		m_camera->SetFreeLook(CAMERA_POSITIONS[m_currentCameraMode], {0, 0.922_pi, 0});
	} break;
	}
}

void GameObjectScene::UpdateCameraName(void) {
	eastl::fixed_string<char, 48> text;
	switch (m_currentCameraMode) {
	case CameraMode::FIXED: {
		text.sprintf("current camera: fixed");
	} break;

	case CameraMode::FOLLOW: {
		text.sprintf("current camera: follow");
	} break;

	case CameraMode::FREE_LOOK: {
		text.sprintf("current camera: free look");
	} break;
	}

	m_currentCameraName->SetDisplayText(text);
}
