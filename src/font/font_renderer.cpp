#include "font_renderer.hh"
#include "../render/renderer.hh"

#include <EASTL/algorithm.h>
#include <EASTL/string_view.h>

#include <psyqo/primitives/common.hh>
#include <psyqo/primitives/control.hh>
#include <psyqo/primitives/sprites.hh>

void FontRenderer::Print(const eastl::string_view& text, const psyqo::Vertex& pos, const psyqo::Color colour,
						 const uint32_t zIndex) {

	auto& renderInstance = Renderer::Instance();

	auto cursor = pos;
	auto* first = m_font->codepoints;
	auto* last = m_font->codepoints + m_font->header.glyphCount;

	// find how much a space advances things by
	auto* it = eastl::binary_search_i(first, last, (uint16_t)(uint8_t)' ');
	auto spaceAdvance = 0;
	if (it != last) {
		spaceAdvance = m_font->glyphs[it - first].advance;
	}

	// first step is break this down into line by line
	size_t lineStartPos = 0, lineEndPos = 0;
	while (lineStartPos <= text.length()) {
		lineEndPos = text.find('\n', lineStartPos);
		auto line = (lineEndPos == eastl::string_view::npos) ? text.substr(lineStartPos)
															 : text.substr(lineStartPos, lineEndPos - lineStartPos);

		size_t visualLineStartPos = 0, visualLineLength = 0, wordStartPos = 0, wordEndPos = 0, prevWordEndPos = 0;
		while (wordStartPos <= line.length()) {
			wordEndPos = line.find(' ', wordStartPos);
			auto word = (wordEndPos == eastl::string_view::npos) ? line.substr(wordStartPos)
																 : line.substr(wordStartPos, wordEndPos - wordStartPos);

			auto wordLength = Measure(word);

			// are we auto wrapping?
			if (m_autoWrap && visualLineLength > 0 && (visualLineLength + spaceAdvance + wordLength) > m_maxWidth) {
				auto visuaLine = line.substr(visualLineStartPos, prevWordEndPos - visualLineStartPos);
				auto visualLineWidth = Measure(visuaLine);

				// handle text alignment
				if (m_alignment == TextAlignment::RIGHT) {
					cursor.x -= visualLineWidth;
				} else if (m_alignment == TextAlignment::CENTRE) {
					cursor.x -= (visualLineWidth / 2);
				}

				DrawLine(visuaLine, cursor, colour, zIndex);

				// prepare the next line
				visualLineStartPos = wordStartPos;
				visualLineLength = 0;

				cursor.x = pos.x;
				cursor.y += m_font->header.lineHeight;
			}

			visualLineLength += visualLineLength > 0 ? spaceAdvance + wordLength : wordLength;

			if (wordEndPos == eastl::string_view::npos) {
				break;
			}

			// ready for the next word
			wordStartPos = wordEndPos + 1;
			prevWordEndPos = wordEndPos;
		}

		auto remaining = line.substr(visualLineStartPos);
		auto remainingWidth = Measure(remaining);

		// handle text alignment
		if (m_alignment == TextAlignment::RIGHT) {
			cursor.x -= remainingWidth;
		} else if (m_alignment == TextAlignment::CENTRE) {
			cursor.x -= (remainingWidth / 2);
		}

		DrawLine(remaining, cursor, colour, zIndex);

		// reached the end, nothing left to do
		if (lineEndPos == eastl::string_view::npos) {
			break;
		}

		// get the cursor ready for the new line
		cursor.x = pos.x;
		cursor.y += m_font->header.lineHeight;

		// and the string pos onto the next character
		lineStartPos = lineEndPos + 1;
	}

	auto& tpage = renderInstance.CurrentBumpAllocator().allocateFragment<psyqo::Prim::TPage>();
	tpage.primitive.attr = m_font->tpage;
	renderInstance.CurrentOrderingTable().insert(tpage, zIndex);
}

void FontRenderer::Print(const eastl::string_view& text, const psyqo::Vertex& pos) {
	Print(text, pos, m_colour, m_zIndex);
}

void FontRenderer::PrintWorld(const eastl::string_view& text, const psyqo::Vec3& pos, const psyqo::Color colour) {
	auto& renderInstance = Renderer::Instance();
	auto* renderActiveCamera = renderInstance.ActiveCamera();
	if (!renderActiveCamera) {
		return;
	}

	// one time setup that wont change
	psyqo::GTE::writeSafe<psyqo::GTE::PseudoRegister::Rotation>(renderActiveCamera->rotationMatrix());
	psyqo::GTE::writeSafe<psyqo::GTE::PseudoRegister::Translation>(psyqo::Vec3{0, 0, 0});

	auto textPos = pos - renderActiveCamera->pos();

	// we dont need to offset it
	psyqo::GTE::writeSafe<psyqo::GTE::PseudoRegister::V0>(textPos);

	// single point rotation/translation
	psyqo::GTE::Kernels::rtps();

	auto sz = psyqo::GTE::readRaw<psyqo::GTE::Register::SZ3>();
	auto zIndex = ((ORDERING_TABLE_SIZE / 3) * 3 * sz) >> 12;
	if (IsOutsideOrderingTable(zIndex)) {
		return;
	}

	// read in sxy2
	psyqo::Vertex vertex;
	psyqo::GTE::read<psyqo::GTE::Register::SXY2>(&vertex.packed);

	Print(text, vertex, colour, zIndex);
}

// make sure you call `Renderer::Instance().Render` AFTER this.
void FontRenderer::PrintWorld(const eastl::string_view& text, const psyqo::Vec3& pos) {
	PrintWorld(text, pos, m_colour);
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
		width += glyph.advance;
	}

	return width;
}

void FontRenderer::DrawLine(const eastl::string_view& line, const psyqo::Vertex cursorPos, const psyqo::Color colour,
							const uint32_t zIndex) {
	auto& renderInstance = Renderer::Instance();
	auto cursor = cursorPos;

	auto* first = m_font->codepoints;
	auto* last = m_font->codepoints + m_font->header.glyphCount;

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

		// setup the sprite in the ordering table, and move the cursor ahead
		auto& sprite = renderInstance.CurrentBumpAllocator().allocateFragment<psyqo::Prim::Sprite>();
		sprite.primitive.position = {static_cast<int16_t>(cursor.x + glyph.xOffset),
									 static_cast<int16_t>(cursor.y + glyph.yOffset)};
		sprite.primitive.size = {glyph.w, glyph.h};
		sprite.primitive.setColor(m_font->header.bpp != 4 ? colour : psyqo::Color{0x80, 0x80, 0x80});
		sprite.primitive.texInfo = {static_cast<uint8_t>(glyph.u + m_font->uOffset),
									static_cast<uint8_t>(glyph.v + m_font->vOffset),
									m_font->clut[(uint8_t)glyph.plane]};

		renderInstance.CurrentOrderingTable().insert(sprite, zIndex);

		cursor.x += glyph.advance;
	}
}
