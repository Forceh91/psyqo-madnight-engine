/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: MIT-0
 */

#include "main_menu.hh"
#include "hud.hh"

#include <cstdint>
#include <madnight.hh>
#include <render/renderer.hh>

void MainMenuScene::start(StartReason reason) {
	auto& instance = Renderer::Instance();
	instance.StartScene();

	// this also gets called when whatever was on top of this scene closes, and that includes our own menu. everything
	// was already added the first time, so all that's left is to show the menu again
	if (reason != StartReason::Create) {
		// unless we closed it to start the game. enabling it here would put it back on top, and `frame` below would
		// never get to run
		if (!m_startGame) {
			m_menu.Enable();
		}

		return;
	}

	// with centred text the position is the middle of the text, so 160 is the middle of the screen
	m_miStart = m_menu.AddMenuItem(MenuItem("START", "Start", {.pos = {160, 50}}));
	m_miStart->SetOnConfirm([this](void) { StartOnConfirm(); });
	m_miStart->SetTextAlignment(TextAlignment::CENTRE);

	m_miCount = m_menu.AddMenuItem(MenuItem("COUNT", "Count: 0", {.pos = {160, 70}}));
	// called with the buttons from `SetCustomInputCallbackButtons` below, while this item is the selected one
	m_miCount->SetOnInputCallback([this](auto button) { CountOnInput(button); });
	m_miCount->SetTextAlignment(TextAlignment::CENTRE);

	m_blurb = m_menu.AddTextHUDElement(TextHUDElement("BLURB", {.pos = {160, 90}}));
	m_blurb->SetTextAlignment(TextAlignment::CENTRE);
	m_blurb->SetAutoWrap(true);
	m_blurb->SetColour({100, 100, 100});
	m_blurb->SetMaxWidth(280); // the screen is 320 wide, but a TV hides some of the edges
	m_blurb->SetDisplayText("Menus can also just display text without it being a menu item so you can add a title");

	// when the menu is active it runs its own frame processing, overriding the current scene's `frame`.
	// it doesn't clear the screen for you, so that a pause menu can sit on top of the game
	m_menu.SetOnFrame([this, &instance](uint32_t d) { instance.Clear({10, 10, 10}); });

	// so we can do our counter
	m_menu.SetCustomInputCallbackButtons({psyqo::AdvancedPad::Button::Left, psyqo::AdvancedPad::Button::Right});
	m_menu.Enable();
}

// only runs once the menu is closed, the menu is a scene of its own that sits on top of this one
void MainMenuScene::frame(void) {
	Renderer::Instance().Clear({10, 10, 10});

	// handle start request from earlier
	if (m_startGame) {
		// `SwitchScene` gives back the scene it replaced, which is this one. nothing in here can be used after
		// the delete
		delete g_madnightEngine.SwitchScene(new HUDScene());
	}
}

void MainMenuScene::StartOnConfirm(void) {
	// we want to leave this scene which means closing the menu scene, and letting this scene know what our intentions
	// are. the menu is still running this function, so the switch itself waits for `frame`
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
