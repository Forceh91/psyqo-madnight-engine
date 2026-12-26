/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: MIT-0
 */

#include "hud.hh"
#include "ui/hud/text_hud_element.hh"

#include <madnight.hh>
#include <render/renderer.hh>

void HUDScene::start(StartReason reason) {
	auto& instance = Renderer::Instance();

	instance.StartScene();

	// avoid duplicating everything that was already here, this runs again when something on top of this scene closes,
	// a pause menu for example
	if (reason != StartReason::Create) {
		m_hud.Enable();
		return;
	}

	m_lives = m_hud.AddTextHUDElement(TextHUDElement("LIVES", {.pos{10, 10}}));
	m_lives->SetDisplayText("4");

	m_score = m_hud.AddTextHUDElement(TextHUDElement("SCORE", {.pos{310, 10}}));
	m_score->SetDisplayText("1234");
	m_score->SetTextAlignment(TextAlignment::RIGHT);

	m_explainer = m_hud.AddTextHUDElement(TextHUDElement("EXPLAINER", {.pos{160, 120}}));
	m_explainer->SetTextAlignment(TextAlignment::CENTRE);
	m_explainer->SetAutoWrap(true);
	m_explainer->SetColour({150, 0, 0});
	m_explainer->SetMaxWidth(280);
	m_explainer->SetDisplayText("A HUD is just what goes over the top of your gameplay and wont get covered up by your "
								"world. It supports both text and sprites, and you can have a custom font per item or "
								"for the whole hud. HUDs do not listen to controller inputs unlike menus.");

	m_hud.Enable();
}

void HUDScene::teardown(TearDownReason reason) { g_madnightEngine.m_input.setOnEvent(nullptr); }

void HUDScene::frame(void) {
	auto& renderInstance = Renderer::Instance();
	// has to come before any text or sprites. it returns how many frames have passed, 0 means this one is already done
	auto deltaTime = renderInstance.Process();
	if (deltaTime == 0) {
		return;
	}

	// in a real game this would be `renderInstance.Render()`, which draws your world
	renderInstance.Clear({10, 10, 10});

	// always last, so it goes on top
	m_hud.Render();
}
