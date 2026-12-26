/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "main_menu.hh"
#include "hud.hh"

#include <cstdint>
#include <madnight.hh>
#include <render/renderer.hh>

void MainMenuScene::start(StartReason reason) {
	auto& instance = Renderer::Instance();
	instance.StartScene();

	// if we're resuming a scene with a menu in it, we need to enable the menu so that it can listen out for inputs
	if (reason != StartReason::Create) {
		if (!m_startGame) { // make sure we dont just re-enable this when we pop out the menu
			m_menu.Enable();
		}

		return;
	}

	m_miStart = m_menu.AddMenuItem(MenuItem("START", "Start", {.pos = {160, 50}}));
	m_miStart->SetOnConfirm([this](void) { StartOnConfirm(); });
	m_miStart->SetTextAlignment(TextAlignment::CENTRE);

	m_miCount = m_menu.AddMenuItem(MenuItem("COUNT", "Count: 0", {.pos = {160, 70}}));
	m_miCount->SetOnInputCallback([this](auto button) { CountOnInput(button); });
	m_miCount->SetTextAlignment(TextAlignment::CENTRE);

	m_blurb = m_menu.AddTextHUDElement(TextHUDElement("BLURB", {.pos = {160, 90}}));
	m_blurb->SetTextAlignment(TextAlignment::CENTRE);
	m_blurb->SetAutoWrap(true);
	m_blurb->SetColour({100, 100, 100});
	m_blurb->SetDisplayText("Menus can also just display text without it being a menu item so you can add a title");

	// when the menu is active it runs its own frame processing, overriding the current scene's `frame`
	m_menu.SetOnFrame([this, &instance](uint32_t d) { instance.Clear({10, 10, 10}); });

	// so we can do our counter
	m_menu.SetCustomInputCallbackButtons({psyqo::AdvancedPad::Button::Left, psyqo::AdvancedPad::Button::Right});
	m_menu.Enable();
}

void MainMenuScene::teardown(TearDownReason reason) {
	if (reason == TearDownReason::Destroy) {
		if (m_menu.IsEnabled()) {
			m_menu.Destroy();
		}
	}
}

void MainMenuScene::frame(void) {
	Renderer::Instance().Clear({10, 10, 10});

	// handle start request from earlier
	if (m_startGame) {
		delete g_madnightEngine.SwitchScene(new HUDScene());
		m_startGame = false;
	}
}

void MainMenuScene::StartOnConfirm(void) {
	// we want to leave this scene which means closing the menu scene, and letting this scene know what our intentions
	// are
	m_startGame = true;
	m_menu.Destroy(); // we cant get back here so destroy it completely, if you did want to come back `Disable`
					  // would be better
}

void MainMenuScene::CountOnInput(psyqo::AdvancedPad::Button button) {
	if (button == psyqo::AdvancedPad::Button::Left) {
		m_counter = m_counter > 0 ? m_counter - 1 : 0;
	} else if (button == psyqo::AdvancedPad::Button::Right) {
		m_counter = m_counter < UINT8_MAX ? m_counter + 1 : UINT8_MAX;
	}

	eastl::fixed_string<char, MENU_MAX_TEXT_LEN> text;
	text.sprintf("Count: %d", m_counter);
	m_miCount->SetText(text);
}
