#include "font_manager.hh"
#include "../madnight.hh"
#include "../render/renderer.hh"

#include <EASTL/string_view.h>

bool FontManager::ParseFont(const uint8_t* data, size_t size, uint16_t x, uint16_t y, uint16_t clutX, uint16_t clutY,
							FontBin* font, bool uploadImmediately) {
	*font = {};

	auto upload = [uploadImmediately](const uint16_t* pixels, int16_t ux, int16_t uy, int16_t w, int16_t h) {
		if (uploadImmediately) {
			Renderer::Instance().VRamUploadImmediate(pixels, ux, uy, w, h);
		} else {
			Renderer::Instance().VRamUpload(pixels, ux, uy, w, h);
		}
	};

	if (data == nullptr || size == 0) {
		printf("FONT: Failed to load font or it has no file size.\n");
		return false;
	}

	if (size < sizeof(FontHeader)) {
		printf("FONT: File size is smaller than expected for this font, aborting load.\n");
		return false;
	}

	const uint8_t* ptr = data;

	// header checks
	__builtin_memcpy(&font->header, data, sizeof(FontHeader));
	if (font->header.magic != FONTBIN_MAGIC) {
		printf("FONT: Invalid magic, aborting load.\n");
		*font = {};
		return false;
	}

	if (font->header.version != 1) {
		printf("FONT: Invalid version, aborting load.\n");
		*font = {};
		return false;
	}

	if (font->header.bpp != 1 && font->header.bpp != 2 && font->header.bpp != 4) {
		printf("FONT: Invalid BPP, aborting load.\n");
		*font = {};
		return false;
	}

	auto expected = sizeof(FontHeader) + 10 * font->header.glyphCount + (font->header.glyphCount & 1 ? 2 : 0) +
					font->header.atlasWidth / 2 * font->header.atlasHeight + (font->header.bpp == 4 ? 32 : 0);
	if (size < expected) {
		printf("FONT: File size is smaller than expected for this font, aborting load.\n");
		*font = {};
		return false;
	}

	ptr += sizeof(FontHeader);

	// sanity checks for tpage
	if ((y % 256) + font->header.atlasHeight > 256 || (x % 64) != 0 || (clutX % 16) != 0) {
		printf("FONT: Atlas would bleed off of tpage, aborting load.\n");
		*font = {};
		return false;
	}

	// codepoints
	size_t codepointsSize = sizeof(uint16_t) * font->header.glyphCount;
	font->codepoints = (uint16_t*)psyqo_malloc(codepointsSize);

	__builtin_memcpy(font->codepoints, ptr, codepointsSize);

	ptr += codepointsSize;

	// handle odd glyph count as there's 2 bytes of zeros
	if (font->header.glyphCount & 1) {
		ptr += 2;
	}

	// glyphs
	size_t glyphInfoSize = sizeof(GlyphInfo) * font->header.glyphCount;
	font->glyphs = (GlyphInfo*)psyqo_malloc(glyphInfoSize);

	__builtin_memcpy(font->glyphs, ptr, glyphInfoSize);

	ptr += glyphInfoSize;

	// upload the font to vram
	upload((const uint16_t*)ptr, x, y, font->header.atlasWidth / 4, font->header.atlasHeight);
	ptr += (font->header.atlasWidth / 2) * font->header.atlasHeight;

	// what tpage did it end up going to
	psyqo::PrimPieces::TPageAttr tpage;
	tpage.setPageX(x / texturePageWidth)
		.setPageY(y / texturePageHeight)
		.enableDisplayArea()
		.set(psyqo::Prim::TPageAttr::Tex4Bits);
	font->tpage = tpage;

	// we generate the clut data now for this font
	// one CLUT per plane: CLUT p shows only bit p of each texel
	/*
		i (texel value):   0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15
		p=0 (bit 0):       . W . W . W . W . W  .  W  .  W  .  W
		p=1 (bit 1):       . . W W . . W W . .  W  W  .  .  W  W
		p=2 (bit 2):       . . . . W W W W . .  .  .  W  W  W  W
		p=3 (bit 3):       . . . . . . . . W W  W  W  W  W  W  W
	*/
	auto bpp = font->header.bpp;
	uint16_t planeCount = 4 / bpp;
	if (bpp != 4) {

		alignas(4) static uint16_t clutData[4][16] = {};
		auto fontShades = bpp == 1 ? c_fontShades1bpp : c_fontShades2bpp;
		auto mask = (1 << bpp) - 1;

		for (int p = 0; p < planeCount; p++) {
			for (int i = 0; i < 16; i++) {
				auto value = (i >> (bpp * p)) & mask; // at 1bpp this is 0 or 1, at 2bpp is 0-3
				clutData[p][i] = fontShades[value];
			}

			// the Vertex constructor turns a VRAM x into the CLUT's 16 pixel column, (x, y) would take it as the column
			font->clut[p] = psyqo::PrimPieces::ClutIndex(psyqo::Vertex{{.x = int16_t(clutX), .y = int16_t(clutY + p)}});
		}

		// now we upload the clut data we generated
		upload((uint16_t*)clutData, clutX, clutY, 16, planeCount);
	} else {
		font->clut[0] = psyqo::PrimPieces::ClutIndex(psyqo::Vertex{{.x = int16_t(clutX), .y = int16_t(clutY)}});

		// load the clut data from the file
		upload((const uint16_t*)ptr, clutX, clutY, 16, planeCount);
	}

	// u/v offsets
	font->uOffset = (x % 64) * 4;
	font->vOffset = (y % 256);

	// font is loaded
	font->isLoaded = true;

	return true;
}

psyqo::Coroutine<> FontManager::LoadFont(const eastl::string_view& name, uint16_t x, uint16_t y, uint16_t clutX,
										 uint16_t clutY, FontBin** fontOut) {
	*fontOut = nullptr;

	auto* font = IsFontLoaded(name);
	if (font != nullptr) {
		*fontOut = font;
		co_return;
	}

	auto fontIx = m_pool.Acquire();
	if (fontIx == INVALID_POOL_ID) {
		co_return;
	}

	auto buffer = co_await g_madnightEngine.m_archiveHelper.LoadFile(name);

	auto* pFont = m_pool.Get(fontIx);
	if (!ParseFont((const uint8_t*)buffer.data(), buffer.size(), x, y, clutX, clutY, pFont)) {
		buffer.clear();
		m_pool.Free(fontIx);
		co_return;
	}

	pFont->id = fontIx;
	pFont->nameHash = HashName(name);

	buffer.clear();
	*fontOut = pFont;
}

FontBin* FontManager::IsFontLoaded(const eastl::string_view& name) { return IsFontLoaded(HashName(name)); }

FontBin* FontManager::IsFontLoaded(uint64_t nameHash) {
	for (auto i = 0; i < MAX_LOADED_FONTS; i++) {
		// find the first loaded mesh that matches this mesh_name
		auto* loadedFont = m_pool.Get(i);
		if (loadedFont && loadedFont->isLoaded && loadedFont->nameHash == nameHash) {
			return loadedFont;
		}
	}

	// can't find a mesh with this file name
	return nullptr;
}

void FontManager::UnloadFont(const eastl::string_view& name) {
	uint64_t hash = HashName(name);
	for (auto i = 0; i < MAX_LOADED_FONTS; i++) {
		auto* font = m_pool.Get(i);
		if (font && font->isLoaded && hash == font->nameHash) {
			FreeLoadedFont(font);
			break;
		}
	}
}

void FontManager::FreeLoadedFont(FontBin* font) {
	if (!font) {
		return;
	}

	m_pool.Free(font->id);

	psyqo_free(font->codepoints);
	psyqo_free(font->glyphs);

	*font = {};
}

void FontManager::GetFontFromName(const eastl::string_view& name, FontBin** out) { *out = IsFontLoaded(name); }

void FontManager::Dump(void) {
	for (auto i = 0; i < m_pool.size(); i++) {
		FreeLoadedFont(m_pool.Get(i));
	}

	m_pool.Dump();
}
