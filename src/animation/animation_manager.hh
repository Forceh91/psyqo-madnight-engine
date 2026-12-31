/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "EASTL/fixed_string.h"
#include "animation.hh"
#include "psyqo/coroutine.hh"

#include <cstddef>

// reads an ANIMBIN file into memory of its own, free it with `psyqo_free`. `nullptr` if there's something wrong with it
AnimationBin* ReadAnimationBin(const uint8_t* data, size_t size);

class AnimationManager final {
	AnimationBin* m_loaded = nullptr; // the last file loaded

	void Unload(AnimationBin* bin);
	void UnloadReplaceable(void);
	AnimationBin* FindFile(uint64_t nameHash);

  public:
	// replaces the last file that was loaded without `keep`. one loaded with it stays until `UnloadAnimation`, for a
	// player that's in every level. a file that's already loaded isn't loaded again
	psyqo::Coroutine<> LoadAnimation(const eastl::string_view& animationsFile, bool keep = false);

	// anything playing an animation from this file stops, and stays in the pose it's in
	void UnloadAnimation(const eastl::string_view& animationsFile);

	// looks through all of the loaded files, starting with the last one. don't hold on to what this gives you after its
	// file is replaced or unloaded
	Animation* GetAnimationFromName(const eastl::fixed_string<char, MAX_ANIMATION_NAME_LENGTH>& animationName);
};
