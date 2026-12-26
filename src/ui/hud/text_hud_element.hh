/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "../../font/font_manager.hh"
#include "../../font/font_renderer.hh"
#include "../../render/colour.hh"
#include "hud_defines.hh"
#include "hud_element.hh"
#include <EASTL/fixed_string.h>

class TextHUDElement final : public HUDElement {
	eastl::fixed_string<char, GAMEPLAY_HUD_ELEMENT_MAX_STR_LEN> m_displayText;
	psyqo::Color m_colour = COLOUR_WHITE;
	FontBin* m_font = nullptr;
	TextAlignment m_alignment = TextAlignment::LEFT;
	bool m_autoWrap = false;
	uint16_t m_maxWidth = SCREEN_SPACE.size.w;

  public:
	TextHUDElement() : HUDElement("", {0, 0}) {};
	TextHUDElement(const eastl::string_view& name, psyqo::Rect rect) : HUDElement(name, rect) {};
	TextHUDElement(const eastl::string_view& name, psyqo::Rect rect, psyqo::Color colour) : TextHUDElement(name, rect) {
		m_colour = colour;
	}
	void SetFont(FontBin* font) { m_font = font; }
	void SetDisplayText(const eastl::string_view& displayText) { m_displayText = displayText.data(); }
	void SetColour(const psyqo::Color colour) { m_colour = colour; }
	void SetPositionSize(psyqo::Rect rect) { m_rect = rect; }

	// the position is the left edge, the centre or the right edge of the text
	void SetTextAlignment(const TextAlignment alignment) { m_alignment = alignment; }

	// wraps when it finds a word that won't fit
	void SetAutoWrap(const bool wrap) { m_autoWrap = wrap; }

	// sets the max width of a line in px, used with `SetAutoWrap`. the width of the screen by default
	void SetMaxWidth(const uint16_t width) { m_maxWidth = width; }

	void Render(const psyqo::Rect& parentRect);
	void Render(const psyqo::Rect& parentRect, FontBin* defaultFont);
};
