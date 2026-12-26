/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "text_hud_element.hh"
#include "../../render/renderer.hh"

void TextHUDElement::Render(const psyqo::Rect& parentRect) { Render(parentRect, nullptr); }

void TextHUDElement::Render(const psyqo::Rect& parentRect, FontBin* fallbackFont) {
	if (!m_isEnabled) {
		return;
	}

	auto& rendererInstance = Renderer::Instance();

	if (m_font == nullptr) {
		m_font = fallbackFont == nullptr ? rendererInstance.SystemFont() : fallbackFont;
	}

	psyqo::Vertex posInParent = {static_cast<int16_t>(parentRect.pos.x + m_rect.pos.x),
								 static_cast<int16_t>(parentRect.pos.y + m_rect.pos.y)};

	FontRenderer fontRenderer(m_font);
	fontRenderer.SetTextAlignment(m_alignment);
	fontRenderer.SetAutoWrap(m_autoWrap);
	fontRenderer.SetMaxWidth(m_maxWidth);
	fontRenderer.Print({m_displayText.data(), m_displayText.size()}, posInParent, m_colour);
}
