/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include <game.hh>
#include <psyqo/coroutine.hh>

class HudMenuTemplate : public MadnightEngineGame {
  public:
	virtual psyqo::Coroutine<> InitialLoad(void) override;
};

extern HudMenuTemplate g_hudMenuTemplate;
