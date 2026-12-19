#include "font_renderer.hh"
#include "../render/renderer.hh"

#include <EASTL/algorithm.h>

#include <psyqo/primitives/common.hh>
#include <psyqo/primitives/control.hh>
#include <psyqo/primitives/sprites.hh>

void FontRenderer::Print(const eastl::string_view& text, const psyqo::Vertex& pos, psyqo::Color colour,
						 uint32_t zIndex) {
	auto& renderInstance = Renderer::Instance();

	auto cursor = pos;
	auto* first = m_font->codepoints;
	auto* last = m_font->codepoints + m_font->header.glyphCount;
	for (auto c : text) {
		if (c == '\n') {
			cursor.x = pos.x;
			cursor.y += m_font->header.lineHeight;
			continue;
		}

		auto* it = eastl::binary_search_i(first, last, (uint16_t)(uint8_t)c);
		if (it == last) {
			continue; // character not in here
		}

		auto& glyph = m_font->glyphs[it - first];
		if (glyph.w == 0) {
			cursor.x += glyph.advance; // if its a space
			continue;
		}

		auto& sprite = renderInstance.CurrentBumpAllocator().allocateFragment<psyqo::Prim::Sprite>();
		sprite.primitive.position = {static_cast<int16_t>(cursor.x + glyph.xOffset),
									 static_cast<int16_t>(cursor.y + glyph.yOffset)};
		sprite.primitive.size = {glyph.w, glyph.h};
		sprite.primitive.setColor(colour);
		sprite.primitive.texInfo = {glyph.u, glyph.v, m_font->clut[(uint8_t)glyph.plane]};

		renderInstance.CurrentOrderingTable().insert(sprite, zIndex);
		cursor.x += glyph.advance;
	}

	auto& tpage = renderInstance.CurrentBumpAllocator().allocateFragment<psyqo::Prim::TPage>();
	tpage.primitive.attr = m_font->tpage;
	renderInstance.CurrentOrderingTable().insert(tpage, zIndex);
}

void FontRenderer::Print(const eastl::string_view& text, const psyqo::Vertex& pos) {
	Print(text, pos, m_colour, m_zIndex);
}
