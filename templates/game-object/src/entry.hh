/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: MIT-0
 */

#pragma once

#include <game.hh>
#include <psyqo/coroutine.hh>

class GameObjectTemplate : public MadnightEngineGame {
  public:
	virtual psyqo::Coroutine<> InitialLoad(void) override;
};

extern GameObjectTemplate g_gameObjectTemplate;
