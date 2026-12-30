/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include <psyqo/coroutine.hh>

#include <EASTL/string_view.h>

struct LevelBinHeader {
	char magic[8] = "";	 // levelbin
	uint8_t version = 0; // 1
	uint8_t unused = 0;
	uint16_t count = 0; // number of objects
};

struct LevelBin {
	LevelBinHeader header;
};

class LevelBinLoader final {
	static constexpr eastl::string_view LEVELBIN_MAGIC = "LEVELBIN";
	enum class LevelBinType : uint8_t { GAME_OBJECT = 0, POINT_LIGHT, PARTICLE_EMITTER, UNKNOWN = 255 };

  public:
	psyqo::Coroutine<> LoadLevel(const eastl::string_view& sceneName);
};
