/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include <cstdint>

#include "../pool/pool.hh"

#include <EASTL/string_view.h>

#include <psyqo/coroutine.hh>
#include <psyqo/primitives/common.hh>

enum class FontPlane : uint8_t {
	Bit0 = 0, // 1bpp: bit 0      2bpp: bits 0-1	4bpp: bits 0-3
	Bit1 = 1, // 1bpp: bit 1      2bpp: bits 2-3	(unused at 4bpp)
	Bit2 = 2, // 1bpp: bit 2      (unused at 2bpp)	(unused at 4bpp)
	Bit3 = 3, // 1bpp: bit 3      (unused at 2bpp)	(unused at 4bpp)
};

// CLUT colour for each plane value: 0 is transparent, the highest value is white.
// 15-bit grey n is n * 0x421 (n in red, green and blue).
static constexpr uint16_t c_fontShades1bpp[2] = {
	0x0000, // transparent
	0x7FFF, // white (31)
};
static constexpr uint16_t c_fontShades2bpp[4] = {
	0x0000, // transparent
	0x294A, // grey 10
	0x56B5, // grey 21
	0x7FFF, // white (31)
};

struct FontHeader {
	uint32_t magic = 0;	 // bytes 'F','N','T','B' -> 0x42544E46 when read as a little-endian
	uint8_t version = 0; // 1
	uint8_t bpp = 0;	 // 1, 2, or 4
	uint16_t glyphCount = 0;
	uint16_t atlasWidth = 0;
	uint16_t atlasHeight = 0;
	uint8_t lineHeight = 0;
	uint8_t baseline = 0;
	uint16_t reserved = 0;
};
static_assert(sizeof(FontHeader) == 16);

struct GlyphInfo {
	uint8_t u = 0, v = 0;			   // top left in the atlas
	uint8_t w = 0, h = 0;			   // glyph rectangle
	int8_t xOffset = 0, yOffset = 0;   // from pen position / top of line
	uint8_t advance = 0;			   // how far the pen moves
	FontPlane plane = FontPlane::Bit0; // which CLUT draws this glyph, used as `clut[glyph.plane]`
};
static_assert(sizeof(GlyphInfo) == 8);

struct FontBin {
	uint16_t id = INVALID_POOL_ID;
	uint64_t nameHash = 0;
	FontHeader header = {};
	uint16_t* codepoints = nullptr;
	GlyphInfo* glyphs = {};

	bool isLoaded = false;
	psyqo::PrimPieces::TPageAttr tpage = {}; // page the atlas was uploaded to, as Tex4Bits
	psyqo::PrimPieces::ClutIndex clut[4];	 // one per plane, or 2 for 2bpp
	uint8_t uOffset = 0, vOffset = 0;		 // glyph uvs are atlas relative, but sprites are tpage specific
};

class FontManager final {
	static constexpr uint32_t FONTBIN_MAGIC = 0x42544E46; // FNTB
	static constexpr uint8_t MAX_LOADED_FONTS = 10;

	Pool<FontBin, MAX_LOADED_FONTS> m_pool;

	FontBin* IsFontLoaded(const eastl::string_view& fontName);
	FontBin* IsFontLoaded(const uint64_t fontNameHash);

  public:
	psyqo::Coroutine<> LoadFont(const eastl::string_view& fontName, uint16_t x, uint16_t y, uint16_t clutX,
								uint16_t clutY, FontBin** fontOut);
	void GetFontFromName(const eastl::string_view& fontName, FontBin** fontOut);
	void UnloadFont(const eastl::string_view& fontName);

	// NOTE: dangerous as it wont check you're not using anything
	void Dump(void);
	void FreeLoadedFont(FontBin* font);
};
