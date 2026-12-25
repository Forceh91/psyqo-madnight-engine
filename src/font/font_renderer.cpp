#include "font_renderer.hh"
#include "../render/renderer.hh"
#include "psyqo/primitives/quads.hh"

#include <EASTL/algorithm.h>
#include <EASTL/string_view.h>

#include <psyqo/xprintf.h>
#include <stdarg.h>

#include <psyqo/primitives/common.hh>
#include <psyqo/primitives/control.hh>
#include <psyqo/primitives/sprites.hh>

void FontRenderer::Print(const eastl::string_view& text, const psyqo::Vertex& pos, const psyqo::Color colour,
						 const uint32_t zIndex) {

	auto& renderInstance = Renderer::Instance();

	// HUD text goes straight onto the gpu's chain, so its texture page has to be set before the glyphs
	if (zIndex == 0) {
		auto& tpage = renderInstance.CurrentBumpAllocator().allocateFragment<psyqo::Prim::TPage>();
		tpage.primitive.attr = m_font->tpage;
		renderInstance.GPU().chain(tpage);
	}

	auto cursor = pos;

	// find how much a space advances things by
	auto* space = FindGlyph(' ');
	auto spaceAdvance = space != nullptr ? space->advance : 0;
	if (m_worldSz > 0) {
		spaceAdvance = eastl::max<uint32_t>(MIN_WORLD_TEXT_GLYPH_SIZE,
											(spaceAdvance * WORLD_TEXT_PROJECTION_DISTANCE) / m_worldSz);
	}

	auto scaledLineHeight = m_font->header.lineHeight;
	if (m_worldSz > 0) {
		scaledLineHeight = eastl::max<uint32_t>(
			MIN_WORLD_TEXT_GLYPH_SIZE, (m_font->header.lineHeight * WORLD_TEXT_PROJECTION_DISTANCE) / m_worldSz);
	}

	// first step is break this down into line by line
	size_t lineStartPos = 0, lineEndPos = 0;
	while (lineStartPos <= text.length()) {
		lineEndPos = text.find('\n', lineStartPos);
		auto line = (lineEndPos == eastl::string_view::npos) ? text.substr(lineStartPos)
															 : text.substr(lineStartPos, lineEndPos - lineStartPos);

		// without wrapping a line is drawn in one go, so the words are only walked when wrapping
		size_t visualLineStartPos = 0, visualLineLength = 0, wordStartPos = 0, wordEndPos = 0, prevWordEndPos = 0;
		while (m_autoWrap && wordStartPos <= line.length()) {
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
				cursor.y += scaledLineHeight;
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

		// handle text alignment, left aligned text does not need measuring
		auto remainingWidth = m_alignment == TextAlignment::LEFT ? 0 : Measure(remaining);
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
		cursor.y += scaledLineHeight;

		// and the string pos onto the next character
		lineStartPos = lineEndPos + 1;
	}

	// in the world the last thing inserted into a bucket is drawn first, so the texture page goes in after the glyphs
	if (zIndex != 0) {
		auto& tpage = renderInstance.CurrentBumpAllocator().allocateFragment<psyqo::Prim::TPage>();
		tpage.primitive.attr = m_font->tpage;
		renderInstance.CurrentOrderingTable().insert(tpage, zIndex);
	}

	m_worldSz = 0;
}

void FontRenderer::Print(const eastl::string_view& text, const psyqo::Vertex& pos) {
	Print(text, pos, m_colour, m_zIndex);
}

void FontRenderer::Printf(const psyqo::Vertex& pos, const psyqo::Color colour, const char* format, ...) {
	va_list args;
	va_start(args, format);
	VPrintf(pos, colour, format, args);
	va_end(args);
}

void FontRenderer::Printf(const psyqo::Vertex& pos, const char* format, ...) {
	va_list args;
	va_start(args, format);
	VPrintf(pos, m_colour, format, args);
	va_end(args);
}

void FontRenderer::VPrintf(const psyqo::Vertex& pos, const psyqo::Color colour, const char* format, va_list args) {
	char text[PRINTF_MAX_LENGTH];

	int length = vsnprintf(text, sizeof(text), format, args);
	if (length < 0) {
		return;
	}

	Print(eastl::string_view(text, eastl::min(size_t(length), sizeof(text) - 1)), pos, colour, m_zIndex);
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

	// if we scale with distance then we'll store the scaling distance here to stop having to calculate it
	if (m_scaleWithDistance) {
		auto furthest = m_font->header.lineHeight * WORLD_TEXT_PROJECTION_DISTANCE / m_minLineHeight;
		m_worldSz = eastl::max<int32_t>(WORLD_TEXT_PROJECTION_DISTANCE, sz > furthest ? furthest : int32_t(sz));
	}

	Print(text, vertex, colour, zIndex);
}

// make sure you call `Renderer::Instance().Render` AFTER this.
void FontRenderer::PrintWorld(const eastl::string_view& text, const psyqo::Vec3& pos) {
	PrintWorld(text, pos, m_colour);
}

const GlyphInfo* FontRenderer::FindGlyph(const uint16_t codepoint) const {
	auto count = m_font->header.glyphCount;
	if (count == 0) {
		return nullptr;
	}

	// fonts mostly hold one run of codepoints (printable ascii), where a glyph's index is its distance from the first
	auto* codepoints = m_font->codepoints;
	uint16_t ix = codepoint - codepoints[0];
	if (ix < count && codepoints[ix] == codepoint) {
		return &m_font->glyphs[ix];
	}

	// otherwise search for it, the codepoints are sorted
	auto* last = codepoints + count;
	auto* it = eastl::binary_search_i(codepoints, last, codepoint);
	if (it == last) {
		return nullptr;
	}

	return &m_font->glyphs[it - codepoints];
}

uint16_t FontRenderer::Measure(const eastl::string_view& text) {
	auto width = 0;
	for (auto c : text) {
		// make sure the character exists
		auto* glyph = FindGlyph((uint8_t)c);
		if (glyph == nullptr) {
			continue;
		}

		auto advance = glyph->advance;
		if (m_worldSz > 0) {
			advance =
				eastl::max<uint32_t>(MIN_WORLD_TEXT_GLYPH_SIZE, (advance * WORLD_TEXT_PROJECTION_DISTANCE) / m_worldSz);
		}

		width += advance;
	}

	return width;
}

void FontRenderer::DrawLine(const eastl::string_view& line, const psyqo::Vertex cursorPos, const psyqo::Color colour,
							const uint32_t zIndex) {
	auto& renderInstance = Renderer::Instance();
	auto cursor = cursorPos;

	// then we can go character by character
	for (auto c : line) {
		// make sure the character exists
		auto* found = FindGlyph((uint8_t)c);
		if (found == nullptr) {
			continue;
		}

		auto& glyph = *found;

		// we dont draw anything for a space, just skip the cursor ahead
		auto advance = glyph.advance;
		if (m_worldSz > 0) {
			advance =
				eastl::max<uint8_t>(MIN_WORLD_TEXT_GLYPH_SIZE, (advance * WORLD_TEXT_PROJECTION_DISTANCE) / m_worldSz);
		}

		if (glyph.w == 0) {
			cursor.x += advance;
			continue;
		}

		psyqo::Vertex glpyhSize = {glyph.w, glyph.h};
		int32_t glyphXOffset = int32_t(glyph.xOffset), glyphYOffset = int32_t(glyph.yOffset);
		if (m_worldSz > 0) {
			glpyhSize = psyqo::Vertex{
				eastl::max<int16_t>(MIN_WORLD_TEXT_GLYPH_SIZE, (glyph.w * WORLD_TEXT_PROJECTION_DISTANCE) / m_worldSz),
				eastl::max<int16_t>(MIN_WORLD_TEXT_GLYPH_SIZE, (glyph.h * WORLD_TEXT_PROJECTION_DISTANCE) / m_worldSz)};

			glyphXOffset = (glyphXOffset * WORLD_TEXT_PROJECTION_DISTANCE) / m_worldSz;
			glyphYOffset = (glyphYOffset * WORLD_TEXT_PROJECTION_DISTANCE) / m_worldSz;

			auto& quad = renderInstance.CurrentBumpAllocator().allocateFragment<psyqo::Prim::TexturedQuad>();
			quad.primitive.pointA = {static_cast<int16_t>(cursor.x + glyphXOffset),
									 static_cast<int16_t>(cursor.y + glyphYOffset)};
			quad.primitive.pointB = {static_cast<int16_t>(cursor.x + glpyhSize.x + glyphXOffset),
									 static_cast<int16_t>(cursor.y + glyphYOffset)};
			quad.primitive.pointC = {static_cast<int16_t>(cursor.x + glyphXOffset),
									 static_cast<int16_t>(cursor.y + glpyhSize.y + glyphYOffset)};
			quad.primitive.pointD = {static_cast<int16_t>(cursor.x + glpyhSize.x + glyphXOffset),
									 static_cast<int16_t>(cursor.y + glpyhSize.y + glyphYOffset)};

			quad.primitive.setColor(m_font->header.bpp != 4 ? colour : psyqo::Color{0x80, 0x80, 0x80});
			quad.primitive.uvA = {static_cast<uint8_t>(glyph.u + m_font->uOffset),
								  static_cast<uint8_t>(glyph.v + m_font->vOffset)};

			quad.primitive.uvB = {static_cast<uint8_t>(glyph.u + m_font->uOffset + glyph.w),
								  static_cast<uint8_t>(glyph.v + m_font->vOffset)};

			quad.primitive.uvC = {static_cast<uint8_t>(glyph.u + m_font->uOffset),
								  static_cast<uint8_t>(glyph.v + m_font->vOffset + glyph.h)};

			quad.primitive.uvD = {static_cast<uint8_t>(glyph.u + m_font->uOffset + glyph.w),
								  static_cast<uint8_t>(glyph.v + m_font->vOffset + glyph.h)};

			quad.primitive.tpage = m_font->tpage;
			quad.primitive.clutIndex = m_font->clut[(uint8_t)glyph.plane];

			renderInstance.CurrentOrderingTable().insert(quad, zIndex);
		} else {

			// setup the sprite in the ordering table, and move the cursor ahead
			auto& sprite = renderInstance.CurrentBumpAllocator().allocateFragment<psyqo::Prim::Sprite>();
			sprite.primitive.position = {static_cast<int16_t>(cursor.x + glyph.xOffset),
										 static_cast<int16_t>(cursor.y + glyph.yOffset)};
			sprite.primitive.size = {glyph.w, glyph.h};
			sprite.primitive.setColor(m_font->header.bpp != 4 ? colour : psyqo::Color{0x80, 0x80, 0x80});
			sprite.primitive.texInfo = {static_cast<uint8_t>(glyph.u + m_font->uOffset),
										static_cast<uint8_t>(glyph.v + m_font->vOffset),
										m_font->clut[(uint8_t)glyph.plane]};

			if (zIndex == 0) {
				renderInstance.GPU().chain(sprite);
			} else {
				renderInstance.CurrentOrderingTable().insert(sprite, zIndex);
			}
		}

		cursor.x += advance;
	}
}
