#include "madnight.hh"
#include "textures/texture_manager.hh"

#include <third_party/snitch/snitch_all.hpp>

using ColorMode = psyqo::Prim::TPageAttr::ColorMode;

static psyqo::Vertex UVOffset(uint16_t x, uint16_t y, ColorMode mode) {
	TimFile tim;
	tim.x = x;
	tim.y = y;
	tim.colourMode = mode;
	return g_madnightEngine.m_textureManager.GetTPageUVForTim(tim).pos;
}

TEST_CASE("the UV offset of a texture at the start of its page is 0") {
	for (auto mode : {ColorMode::Tex4Bits, ColorMode::Tex8Bits, ColorMode::Tex16Bits}) {
		CHECK(UVOffset(704, 256, mode).x == 0);
		CHECK(UVOffset(704, 256, mode).y == 0);
	}
}

TEST_CASE("the UV offset counts texels, not VRAM pixels") {
	// 16 VRAM pixels and 64 lines into the page
	CHECK(UVOffset(720, 64, ColorMode::Tex4Bits).x == 64);
	CHECK(UVOffset(720, 64, ColorMode::Tex8Bits).x == 32);
	CHECK(UVOffset(720, 64, ColorMode::Tex16Bits).x == 16);
	CHECK(UVOffset(720, 64, ColorMode::Tex4Bits).y == 64);
	CHECK(UVOffset(720, 64, ColorMode::Tex16Bits).y == 64);
}
