/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "../helpers/world_space.hh"
#include "../render/clip.hh"
#include "font_manager.hh"

#include <EASTL/string_view.h>

#include <cstdint>
#include <psyqo/primitives/common.hh>
#include <psyqo/vector.hh>
#include <stdarg.h>

enum class TextAlignment : uint8_t { LEFT = 0, CENTRE, RIGHT };

class FontRenderer final {
  public:
	static constexpr size_t PRINTF_MAX_LENGTH = 128;
	static constexpr auto WORLD_TEXT_PROJECTION_DISTANCE = (3.0_ws).value;
	static constexpr auto MIN_WORLD_TEXT_GLYPH_SIZE = 1;

	FontRenderer(FontBin* font) : m_font(font) {};
	FontRenderer(FontBin* font, TextAlignment alignment) : m_font(font), m_alignment(alignment) {};
	FontRenderer(FontBin* font, psyqo::Color colour) : m_font(font), m_colour(colour) {};
	FontRenderer(FontBin* font, psyqo::Color colour, uint32_t zIndex)
		: m_font(font), m_colour(colour), m_zIndex(zIndex) {};
	FontRenderer(FontBin* font, psyqo::Color colour, TextAlignment alignment, uint32_t zIndex)
		: m_font(font), m_colour(colour), m_alignment(alignment), m_zIndex(zIndex) {};

	// if you specify z index as 0 (the default) then its classed as HUD: it goes straight onto the gpu's chain, so it
	// is drawn on top of everything chained before it. print HUD text AFTER `Renderer::Instance().Render`, or it ends
	// up underneath the world. it also works in scenes that only `Clear` the screen, like a loading scene. any other z
	// index mixes it in with game objects etc. through the ordering table, so call `Render` after it. either way, call
	// `Renderer::Instance().Process` first that frame, it starts the allocator the glyphs come from. note that `colour`
	// has no impact on 4bpp fonts as those will come with their own baked in colours.
	void Print(const eastl::string_view& text, const psyqo::Vertex& pos, const psyqo::Color colour,
			   const uint32_t zIndex = 0);

	// as above, with the colour and z index this renderer was made with
	void Print(const eastl::string_view& text, const psyqo::Vertex& pos);

	// printf style formatting into a buffer of `PRINTF_MAX_LENGTH` (longer text is cut short), then `Print`ed at this
	// renderer's z index
	void Printf(const psyqo::Vertex& pos, const psyqo::Color colour, const char* format, ...)
		__attribute__((format(printf, 4, 5)));
	void Printf(const psyqo::Vertex& pos, const char* format, ...) __attribute__((format(printf, 3, 4)));

	// make sure you call `Renderer::Instance().Render` AFTER this.
	// note that `colour` has no impact on 4bpp fonts as those will come with their own baked in colours.
	// note that the `pos` argument is the top left corner, so for best results you'll want to centre align.
	// note that this wont scale the text size.
	void PrintWorld(const eastl::string_view& text, const psyqo::Vec3& pos, const psyqo::Color colour);

	// make sure you call `Renderer::Instance().Render` AFTER this.
	// note that the `pos` argument is the top left corner, so for best results you'll want to centre align.
	// note that this wont scale the text size.
	void PrintWorld(const eastl::string_view& text, const psyqo::Vec3& pos);

	// left/right/centre aligned text
	void SetTextAlignment(const TextAlignment alignment) { m_alignment = alignment; }

	// wraps when it finds a word that won't fit
	void SetAutoWrap(const bool wrap) { m_autoWrap = wrap; }

	// sets the max width of the text container in px, used with `SetAutoWrap`
	void SetMaxWidth(const uint16_t width) { m_maxWidth = width; }

	// makes `PrintWorld` scale the label based on the distance from the camera
	// `minLineHeight` is in pixels, defaulted to 1px
	void ScaleWithDistance(const uint8_t minLineHeight = 1) {
		m_scaleWithDistance = true;
		m_minLineHeight = eastl::max<uint8_t>(1, minLineHeight);
	}

	// turns off distance scaling if you previously enabled it, off by default
	void DisableScaleWithDistance(void) { m_scaleWithDistance = false; }

  private:
	// returns the length of the current line
	uint16_t Measure(const eastl::string_view& text);
	// what both `Printf`s do once they have their va_list
	void VPrintf(const psyqo::Vertex& pos, const psyqo::Color colour, const char* format, va_list args);
	// the glyph for a codepoint, or nullptr if the font does not have it
	const GlyphInfo* FindGlyph(const uint16_t codepoint) const;
	void DrawLine(const eastl::string_view& text, const psyqo::Vertex cursorPos, const psyqo::Color colour,
				  const uint32_t zIndex);

	FontBin* m_font = nullptr;
	psyqo::Color m_colour = {200, 200, 200};
	uint32_t m_zIndex = 0;
	TextAlignment m_alignment = TextAlignment::LEFT;
	bool m_autoWrap = false;
	uint16_t m_maxWidth = SCREEN_SPACE.size.w;
	bool m_scaleWithDistance = false;
	uint8_t m_minLineHeight = 1;

	int32_t m_worldSz = 0;
};
