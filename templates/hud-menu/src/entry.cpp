/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "entry.hh"
#include "scenes/main_menu.hh"

#include <madnight.hh>

#include <psyqo/coroutine.hh>

#include <EASTL/vector.h>

HudMenuTemplate g_hudMenuTemplate;
MadnightEngineGame& g_madnightEngineGame = g_hudMenuTemplate;

psyqo::Coroutine<> HudMenuTemplate::InitialLoad(void) {
	// this is where you can specify files to load off the disc, we dont have any for this template though
	// so we can pass an empty list
	eastl::vector<LoadQueue> queue = {};
	co_await g_madnightEngine.HardLoadingScreen(eastl::move(queue), new MainMenuScene());
}

int main() { return g_madnightEngine.run(); }
