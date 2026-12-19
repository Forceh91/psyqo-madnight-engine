#include "font_renderer.hh"
#include "../render/clip.hh"
#include "../render/renderer.hh"

#include <EASTL/algorithm.h>

#include <psyqo/primitives/common.hh>
#include <psyqo/primitives/control.hh>
#include <psyqo/primitives/sprites.hh>

void FontRenderer::Print(const eastl::string_view& text, const psyqo::Vertex& pos, const psyqo::Color colour,
						 const uint32_t zIndex) {
	auto& renderInstance = Renderer::Instance();

	auto cursor = pos;
	auto* first = m_font->codepoints;
	auto* last = m_font->codepoints + m_font->header.glyphCount;

	// first step is break this down into line by line
	size_t startPos = 0, endPos = 0;
	while (startPos <= text.length()) {
		endPos = text.find('\n', startPos);
		auto line =
			(endPos == eastl::string_view::npos) ? text.substr(startPos) : text.substr(startPos, endPos - startPos);

		// measure how long the line is
		auto length = Measure(line);

		// handle text alignment
		if (m_alignment == TextAlignment::RIGHT) {
			cursor.x -= length;
		} else if (m_alignment == TextAlignment::CENTRE) {
			cursor.x -= (length / 2);
		}

		// then we can go character by character
		for (auto c : line) {
			// make sure the character exists
			auto* it = eastl::binary_search_i(first, last, (uint16_t)(uint8_t)c);
			if (it == last) {
				continue;
			}

			auto& glyph = m_font->glyphs[it - first];

			// we dont draw anything for a space, just skip the cursor ahead
			if (glyph.w == 0) {
				cursor.x += glyph.advance;
				continue;
			}

			// if the cursor will end past the screen, wrap around
			if (m_autoWrap && (cursor.x + glyph.advance) > SCREEN_SPACE.size.w) {
				cursor.x = m_alignment == TextAlignment::LEFT ? pos.x : pos.x - length;
				cursor.y += m_font->header.lineHeight;
			}

			// setup the sprite in the ordering table, and move the cursor ahead
			auto& sprite = renderInstance.CurrentBumpAllocator().allocateFragment<psyqo::Prim::Sprite>();
			sprite.primitive.position = {static_cast<int16_t>(cursor.x + glyph.xOffset),
										 static_cast<int16_t>(cursor.y + glyph.yOffset)};
			sprite.primitive.size = {glyph.w, glyph.h};
			sprite.primitive.setColor(colour);
			sprite.primitive.texInfo = {glyph.u, glyph.v, m_font->clut[(uint8_t)glyph.plane]};

			renderInstance.CurrentOrderingTable().insert(sprite, zIndex);

			cursor.x += glyph.advance;
		}

		// reached the end, nothing left to do
		if (endPos == eastl::string_view::npos) {
			break;
		}

		// get the cursor ready for the new line
		cursor.x = pos.x;
		cursor.y += m_font->header.lineHeight;

		// and the string pos onto the next character
		startPos = endPos + 1;
	}

	auto& tpage = renderInstance.CurrentBumpAllocator().allocateFragment<psyqo::Prim::TPage>();
	tpage.primitive.attr = m_font->tpage;
	renderInstance.CurrentOrderingTable().insert(tpage, zIndex);
}

void FontRenderer::Print(const eastl::string_view& text, const psyqo::Vertex& pos) {
	Print(text, pos, m_colour, m_zIndex);
}

uint16_t FontRenderer::Measure(const eastl::string_view& text) {
	auto* first = m_font->codepoints;
	auto* last = m_font->codepoints + m_font->header.glyphCount;

	auto width = 0;
	for (auto c : text) {
		// make sure the character exists
		auto* it = eastl::binary_search_i(first, last, (uint16_t)(uint8_t)c);
		if (it == last) {
			continue;
		}

		auto& glyph = m_font->glyphs[it - first];

		// handle the auto wrap creating new lines
		if (m_autoWrap && (width + glyph.advance) > SCREEN_SPACE.size.w) {
			break;
		}

		width += glyph.advance;
	}

	return width;
}
