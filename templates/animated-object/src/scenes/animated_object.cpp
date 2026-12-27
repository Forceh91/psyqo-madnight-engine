/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: MIT-0
 */

#include "animated_object.hh"

#include <madnight.hh>
#include <render/renderer.hh>

// `_ws` is world space, and 0.5_ws is a metre. up is negative, so this is 1.6 metres off the ground
static constexpr psyqo::FixedPoint<> CAMERA_Y_POS = -0.8_ws;
static constexpr psyqo::Vec3 CAMERA_POSITIONS[3] = {
	{0, CAMERA_Y_POS, 0.5_ws},		  // fixed
	{0, CAMERA_Y_POS, 0.5_ws},		  // follow, not used. it works out its own position from what it follows
	{-0.25_ws, CAMERA_Y_POS, 0.5_ws}, // free
};

void AnimatedObjectScene::start(StartReason reason) {
	auto& instance = Renderer::Instance();

	instance.StartScene();

	// give this scene input handling
	SetupInput();

	// avoid duplicating everything that was already here, this runs again when something on top of this scene closes,
	// a pause menu for example
	if (reason != StartReason::Create) {
		m_hud.Enable();
		return;
	}

	// a game object is something in the world with a position and rotation. the mesh and texture need to be loaded
	// already, see `InitialLoad` in entry.cpp, and use the same names. this gives back `nullptr` once there are 500 of
	// them, so check for that if your game creates a lot
	m_hero = g_madnightEngine.m_gameObjectManager.CreateGameObject("HERO", m_heroPos, {0, 0, 0});
	m_hero->SetMesh("MODELS/HERO.MB");
	m_hero->SetTexture("TEXTURES/HERO.TIM");

	// give the hero an animation from the pool, again this needs to be loaded before we do this. this is the name of
	// the animation, NOT the name of the animation file. this is because you can only have one loaded animbin at a time
	// so all of your animations would go in one file. note that gameobjects with the same mesh will share animation
	// frames right now. this gives back `nullptr` if there's no animation with that name, and then nothing plays
	m_heroAnim = g_madnightEngine.m_animationManager.GetAnimationFromName("walk");

	// set up the camera and tell the renderer about it. the renderer only keeps a pointer to it, and this one goes away
	// with the scene, so the next scene has to set its own
	m_camera.SetFixed(CAMERA_POSITIONS[m_currentCameraMode]);
	m_camera.SetAngle({0, 0, 0});

	m_camera.LookAt(&m_heroCameraPos);
	instance.SetActiveCamera(&m_camera);

	m_currentCameraName = m_hud.AddTextHUDElement(TextHUDElement("CAMERA", {.pos{10, 180}}));

	m_cameraControls = m_hud.AddTextHUDElement(TextHUDElement("CAM_CONTROL", {.pos{10, 200}}));
	m_cameraControls->SetDisplayText("select: change cam, d-pad/analog: move cam");

	m_animControls = m_hud.AddTextHUDElement(TextHUDElement("ANIM_CONTROL", {.pos{10, 220}}));
	m_animControls->SetDisplayText("start/stop anim: triangle");

	m_hud.Enable();
}

void AnimatedObjectScene::teardown(TearDownReason reason) { g_madnightEngine.m_input.setOnEvent(nullptr); }

void AnimatedObjectScene::frame(void) {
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
	m_camera.Process(deltaTime);

	// now tell the renderer to render our game objects. this also clears the screen
	renderInstance.Render();

	// always last, so it goes on top
	m_hud.Render();
}

void AnimatedObjectScene::SetupInput(void) {
	g_madnightEngine.m_input.setOnEvent([&](auto event) {
		if (event.type != psyqo::AdvancedPad::Event::ButtonReleased) {
			return;
		}

		// cycle camera modes when we press select button. good for things that happen once per press, `ProcessInput`
		// is for buttons you hold down
		if (event.button == psyqo::AdvancedPad::Button::Select) {
			m_currentCameraMode =
				m_currentCameraMode < CameraMode::FREE_LOOK ? m_currentCameraMode + 1 : CameraMode::FIXED;

			SwitchToNewCamera();
		}

		// toggle the animation on/off when the user presses triangle
		if (event.button == psyqo::AdvancedPad::Button::Triangle) {
			if (!m_isAnimPlaying) {
				// apply an animation to the hero's mesh skeleton. once an animation is set on a skeleton, it will
				// automatically play during rendering no need for you to manually play the animation. it always starts
				// from the first frame, so only set it when it changes. doing it every frame would keep him on that
				// one. whether it loops is saved in the animation file
				g_madnightEngine.m_skeletonController.SetAnimation(m_hero->mesh()->skeleton, m_heroAnim);
			} else {
				// remove the animation from the hero's mesh skeleton. he stays in the pose he was in, so for him to
				// stand still properly you'd set a standing animation instead
				g_madnightEngine.m_skeletonController.ClearAnimation(m_hero->mesh()->skeleton);
			}

			m_isAnimPlaying = !m_isAnimPlaying;
		}
	});
}

void AnimatedObjectScene::ProcessInput(uint32_t deltaTime) {
	if (m_currentCameraMode == CameraMode::FIXED) {
		return;
	}

	const auto pad1 = psyqo::AdvancedPad::Pad::Pad1a;
	// named after the axis it turns around, so x is up/down and y is left/right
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
		// free look, we move the angle ourselves. the clamp stops it from going all the way over
		auto camRotation = m_camera.angle();
		auto deltaRotationX = camRotation->x + (rotationX >> 5) * rotationSpeed * deltaTime;
		m_camera.SetAngle(eastl::clamp(deltaRotationX, -0.3_pi, 0.3_pi),
						  camRotation->y + (rotationY >> 5) * rotationSpeed * deltaTime, camRotation->z);
	} else {
		// follow, this moves the camera around the hero and has its own limits for up/down
		m_camera.UpdateOrbitAngles(-(rotationX >> 5) * rotationSpeed, (rotationY >> 5) * rotationSpeed, deltaTime);
	}
}

void AnimatedObjectScene::SwitchToNewCamera(void) {
	// start every mode from the same place, otherwise it carries on from wherever the last one was left
	m_camera.SetAngle({0, 0, 0});
	m_camera.SetOrbitAngle({0, 0, 0});

	switch (m_currentCameraMode) {
	case CameraMode::FIXED: {
		m_camera.SetFixed(CAMERA_POSITIONS[m_currentCameraMode]);
		m_camera.LookAt(&m_heroCameraPos);
	} break;

	case CameraMode::FOLLOW: { // follow auto looks at the target, and moves with it
		m_camera.SetFollow(&m_heroCameraPosFollow, 1.0_ws);
	} break;

	case CameraMode::FREE_LOOK: {
		// `LookAt` is no good here. it turns the camera but not the angle that `ProcessInput` adds to, so the next
		// frame would undo it. so this is the angle to face the hero from here, and 0 would face along +z. it's
		// atan2(hero.x - camera.x, hero.z - camera.z)
		m_camera.SetFreeLook(CAMERA_POSITIONS[m_currentCameraMode], {0, 0.922_pi, 0});
	} break;
	}
}

void AnimatedObjectScene::UpdateCameraName(void) {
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
