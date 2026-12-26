/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include <ui/menu/menu.hh>

#include <psyqo/advancedpad.hh>
#include <psyqo/scene.hh>

class MainMenuScene final : public psyqo::Scene {
	void start(StartReason reason) override;
	void frame() override;
	void teardown(TearDownReason reason) override;

	void StartOnConfirm(void);
	void CountOnInput(psyqo::AdvancedPad::Button button);

	Menu m_menu = Menu("MAIN_MENU", {0, 0, 0, 0});

	MenuItem* m_miStart = nullptr;
	MenuItem* m_miCount = nullptr;

	TextHUDElement* m_blurb = nullptr;

	bool m_startGame = false;
	uint8_t m_counter = 0;
};
