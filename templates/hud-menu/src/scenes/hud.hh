/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "ui/hud/text_hud_element.hh"
#include <ui/hud/gameplay_hud.hh>

#include <psyqo/scene.hh>

class HUDScene final : public psyqo::Scene {
	void start(StartReason reason) override;
	void teardown(TearDownReason reason) override;
	void frame() override;

	GameplayHUD m_hud = GameplayHUD("Tech demo HUD", {.pos = {0, 0}, .size = {320, 240}});
	TextHUDElement* m_lives = nullptr;
	TextHUDElement* m_score = nullptr;
	TextHUDElement* m_explainer = nullptr;
};
