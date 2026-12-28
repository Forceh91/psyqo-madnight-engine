/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: MIT-0
 */

#include "entry.hh"
#include "scenes/billboards_particles.hh"

#include <helpers/load_queue.hh>
#include <madnight.hh>

#include <psyqo/coroutine.hh>

#include <EASTL/vector.h>

// the engine looks for `g_madnightEngineGame`, and calls `InitialLoad` on it once everything is set up
BillboardsParticlesTemplate g_billboardsParticlesTemplate;
MadnightEngineGame& g_madnightEngineGame = g_billboardsParticlesTemplate;

psyqo::Coroutine<> BillboardsParticlesTemplate::InitialLoad(void) {
	// this is where you can specify files to load off the disc, we dont have any for this template though
	// so we can pass an empty list
	eastl::vector<LoadQueue> queue = {};
	// shows a loading screen while the files load, then switches to the scene
	co_await g_madnightEngine.HardLoadingScreen(eastl::move(queue), new BillboardsParticlesScene());
}

int main() { return g_madnightEngine.run(); }
