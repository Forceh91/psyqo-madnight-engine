/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: MIT-0
 */

#pragma once

#include <game.hh>
#include <psyqo/coroutine.hh>

class BillboardsParticlesTemplate : public MadnightEngineGame {
  public:
	virtual psyqo::Coroutine<> InitialLoad(void) override;
};

extern BillboardsParticlesTemplate g_billboardsParticlesTemplate;
