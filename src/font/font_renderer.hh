/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "font_manager.hh"

#include <EASTL/string_view.h>

#include <psyqo/primitives/common.hh>
#include <psyqo/vector.hh>

class FontRenderer final {
  public:
	FontRenderer(FontBin* font) : m_font(font) {};
	FontRenderer(FontBin* font, psyqo::Color colour) : m_font(font), m_colour(colour) {};
	FontRenderer(FontBin* font, psyqo::Color colour, uint32_t zIndex)
		: m_font(font), m_colour(colour), m_zIndex(zIndex) {};

	// if you specify z index as 0 (the default) then its classed as HUD, otherwise its drawn in the world
	void Print(const eastl::string_view& text, const psyqo::Vertex& pos, psyqo::Color colour, uint32_t zIndex = 0);
	void Print(const eastl::string_view& text, const psyqo::Vertex& pos);

  private:
	FontBin* m_font = nullptr;
	psyqo::Color m_colour = {0, 0, 0};
	uint32_t m_zIndex = 0;
};
