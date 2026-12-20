/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "../render/clip.hh"
#include "font_manager.hh"

#include <EASTL/string_view.h>

#include <cstdint>
#include <psyqo/primitives/common.hh>
#include <psyqo/vector.hh>

enum class TextAlignment : uint8_t { LEFT = 0, CENTRE, RIGHT };

class FontRenderer final {
  public:
	FontRenderer(FontBin* font) : m_font(font) {};
	FontRenderer(FontBin* font, TextAlignment alignment) : m_font(font), m_alignment(alignment) {};
	FontRenderer(FontBin* font, psyqo::Color colour) : m_font(font), m_colour(colour) {};
	FontRenderer(FontBin* font, psyqo::Color colour, uint32_t zIndex)
		: m_font(font), m_colour(colour), m_zIndex(zIndex) {};
	FontRenderer(FontBin* font, psyqo::Color colour, TextAlignment alignment, uint32_t zIndex)
		: m_font(font), m_colour(colour), m_alignment(alignment), m_zIndex(zIndex) {};

	// if you specify z index as 0 (the default) then its classed as HUD, otherwise its mixed in with game objects etc.
	// make sure you call `Renderer::Instance().Render` AFTER this.
	// note that `colour` has no impact on 4bpp fonts as those will come with their own baked in colours.
	void Print(const eastl::string_view& text, const psyqo::Vertex& pos, const psyqo::Color colour,
			   const uint32_t zIndex = 0);

	// if you specify z index as 0 (the default) then its classed as HUD, otherwise its drawn in the world.
	// make sure you call `Renderer::Instance().Render` AFTER this.
	void Print(const eastl::string_view& text, const psyqo::Vertex& pos);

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

	void SetMaxWidth(const uint16_t width) { m_maxWidth = width; }

  private:
	// returns the length of the current line
	uint16_t Measure(const eastl::string_view& text);
	void DrawLine(const eastl::string_view& text, const psyqo::Vertex cursorPos, const psyqo::Color colour,
				  const uint32_t zIndex);

	FontBin* m_font = nullptr;
	psyqo::Color m_colour = {200, 200, 200};
	uint32_t m_zIndex = 0;
	TextAlignment m_alignment = TextAlignment::LEFT;
	bool m_autoWrap = false;
	uint16_t m_maxWidth = SCREEN_SPACE.size.w;
};
