/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: MIT-0
 */

#include "billboards_particles.hh"

#include <madnight.hh>
#include <render/renderer.hh>

// `_ws` is world space, and 0.5_ws is a metre. up is negative, so this is 1.2 metres off the ground
static constexpr psyqo::FixedPoint<> CAMERA_Y_POS = -0.6_ws;
static constexpr psyqo::Vec3 CAMERA_POSITIONS[3] = {
	{0, CAMERA_Y_POS, 0.5_ws},		  // fixed
	{0.4_ws, CAMERA_Y_POS, 0.45_ws},  // follow, not used. it works out its own position from what it follows
	{-0.4_ws, CAMERA_Y_POS, 0.45_ws}, // free
};

void BillboardsParticlesScene::start(StartReason reason) {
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

	// an emitter spawns particles around a position. the numbers are how wide the circle they spawn on is, how many
	// particles a second, and how many seconds each one lives. this gives back `nullptr` once there are 10 emitters
	m_fire = g_madnightEngine.m_particleEmitterManager.CreateParticleEmitter("FIRE", m_firePos, 0.2_ws, 40, 2);
	if (m_fire) {
		// 2d particles are sprites, 3d ones are quads and cost more to draw. a 2d one doesnt get drawn if its over 30
		// pixels tall on screen, so keep the camera a bit away from big ones
		m_fire->SetParticles2D(true);
		// where these take two values, the first is what a particle starts out with and the second is what it has at
		// the end of its life. so here they get smaller, go from orange to dark red, and slow down on the way up
		m_fire->SetParticleSize({0.16_ws, 0.16_ws}, {0.05_ws, 0.05_ws});
		m_fire->SetParticleColour({255, 170, 60}, {120, 30, 16});
		m_fire->SetParticleVelocity({0, -0.35_ws, 0}, {0.05_ws, -0.1_ws, 0});
		m_fire->Start();
	}

	// a badly done snow effect. you could attach this to your camera movement for a better effect in a game
	// you could also assign an actual snow flake texture to it too
	m_snow = g_madnightEngine.m_particleEmitterManager.CreateParticleEmitter("SNOW", m_snowPos, 1.0_ws, 20, 15);
	if (m_snow) {
		m_snow->SetParticles2D(true);
		m_snow->SetParticleSize({0.08_ws, 0.08_ws}, {0.01_ws, 0.01_ws});
		m_snow->SetParticleColour({255, 255, 255}, {220, 220, 220});
		m_snow->SetParticleVelocity({0, 0.15_ws, 0}, {0.05_ws, 0.1_ws, 0});
		m_snow->SetSpawnInsideRadius(true); // allow for particles to spawn anywhere within the circle of the emitter,
											// rather than just on the edge of it
		m_snow->SetParticleVelocitySpread({0.1_ws, 0, 0.1_ws}); // snow doesnt fall straight down, it kinda wafts about
		m_snow->Start();
	}

	// particles are essentially just billboards anyway but heres an example of how you do a billboard without it being
	// a particle. a billboard is a quad that will always face the camera, useful for things like trees. this gives back
	// `nullptr` once there are 200 of them
	m_billboard = g_madnightEngine.m_billboardManager.CreateBillboard("thing", m_billboardPos, {0.25_ws, 0.5_ws});
	if (m_billboard) {
		m_billboard->SetColour({100, 200, 50});
	}

	// set up the camera and tell the renderer about it. the renderer only keeps a pointer to it, and this one goes away
	// with the scene, so the next scene has to set its own
	m_camera.SetFixed(CAMERA_POSITIONS[m_currentCameraMode]);
	m_camera.SetAngle({0, 0, 0});

	m_camera.LookAt(&m_lookPos);
	instance.SetActiveCamera(&m_camera);

	m_currentCameraName = m_hud.AddTextHUDElement(TextHUDElement("CAMERA", {.pos{10, 200}}));

	m_cameraControls = m_hud.AddTextHUDElement(TextHUDElement("CAMERA", {.pos{10, 220}}));
	m_cameraControls->SetDisplayText("select: change cam, d-pad/analog: move cam");

	m_hud.Enable();
}

void BillboardsParticlesScene::teardown(TearDownReason reason) { g_madnightEngine.m_input.setOnEvent(nullptr); }

void BillboardsParticlesScene::frame(void) {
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

	// when you have particles its up to you when they are active, so you decide when to process the logic behind
	// "animating" them. they only spawn and move when you do this, and it should always be done before rendering
	if (m_fire) {
		m_fire->Process(deltaTime);
	}

	if (m_snow) {
		m_snow->Process(deltaTime);
	}

	// now tell the renderer to render everything, particles and billboards too. this also clears the screen
	renderInstance.Render();

	// always last, so it goes on top
	m_hud.Render();
}

void BillboardsParticlesScene::SetupInput(void) {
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
	});
}

void BillboardsParticlesScene::ProcessInput(uint32_t deltaTime) {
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
		// follow, this moves the camera around the fire and has its own limits for up/down
		m_camera.UpdateOrbitAngles(-(rotationX >> 5) * rotationSpeed, (rotationY >> 5) * rotationSpeed, deltaTime);
	}
}

void BillboardsParticlesScene::SwitchToNewCamera(void) {
	// start every mode from the same place, otherwise it carries on from wherever the last one was left
	m_camera.SetAngle({0, 0, 0});
	m_camera.SetOrbitAngle({0, 0, 0});

	switch (m_currentCameraMode) {
	case CameraMode::FIXED: {
		m_camera.SetFixed(CAMERA_POSITIONS[m_currentCameraMode]);
	} break;

	case CameraMode::FOLLOW: { // follow auto looks at the target, and moves with it if it moves
		m_camera.SetFollow(&m_lookPos, 1.0_ws);
	} break;

	case CameraMode::FREE_LOOK: {
		m_camera.SetFreeLook(CAMERA_POSITIONS[m_currentCameraMode]);
	} break;
	}

	m_camera.LookAt(&m_lookPos);
}

void BillboardsParticlesScene::UpdateCameraName(void) {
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
