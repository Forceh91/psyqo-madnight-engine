/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: MIT-0
 */

#include "entry.hh"
#include "scenes/animated_object.hh"

#include <helpers/load_queue.hh>
#include <madnight.hh>

#include <psyqo/coroutine.hh>

#include <EASTL/vector.h>

// the engine looks for `g_madnightEngineGame`, and calls `InitialLoad` on it once everything is set up
AnimatedObjectTemplate g_animatedObjectTemplate;
MadnightEngineGame& g_madnightEngineGame = g_animatedObjectTemplate;

// the image `make` packs everything in `assets/` into. the names below are the paths inside of `assets/`
const char* g_gameIsoName = "build/assets.bin";

psyqo::Coroutine<> AnimatedObjectTemplate::InitialLoad(void) {
	// this is where you can specify files to load off the disc. for longer lists, you can use a scene file
	// the numbers after a texture are where it goes in vram: x and y, then x and y of its colours (the clut)
	eastl::vector<LoadQueue> queue = {{"MODELS/HERO.MB", LoadFileType::OBJECT},
									  {"TEXTURES/HERO.TIM", LoadFileType::TEXTURE, 320, 0, 0, 240},
									  {"ANIMS/HERO.AB", LoadFileType::ANIMATION}};
	// shows a loading screen while the files load, then switches to the scene
	co_await g_madnightEngine.HardLoadingScreen(eastl::move(queue), new AnimatedObjectScene());
}

int main() { return g_madnightEngine.run(); }
