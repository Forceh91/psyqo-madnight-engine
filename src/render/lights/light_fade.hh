/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include <EASTL/array.h>

#include <psyqo/gte-registers.hh>

// everything in here works with raw values, where 128 is 1.0_ws. as a `FixedPoint` the square of a distance
// has hardly any digits left, and for 0.4_ws it's already 0

// the GTE registers are 16 bit, and so is a vertex
static constexpr int32_t MAX_LIGHT_RADIUS = INT16_MAX;
static constexpr int32_t MIN_LIGHT_RADIUS = 32;

// 2^30 / sqrt(x) for x from 2^30 up to 2^32, in 96 steps of 2^25. no square roots needed in here
static constexpr int INV_SQRT_FIRST = 32;
consteval eastl::array<uint16_t, 96> MakeInvSqrtTable(void) {
	eastl::array<uint16_t, 96> table = {};
	for (int i = 0; i < 96; i++) {
		const double x = (INV_SQRT_FIRST + i + 0.5) * (1 << 25);
		double root = 65536.0;
		for (int j = 0; j < 20; j++) {
			root = (root + x / root) / 2;
		}
		table[i] = uint16_t((1 << 30) / root + 0.5);
	}
	return table;
}
inline constexpr auto c_invSqrt = MakeInvSqrtTable();

inline uint32_t MulHigh(uint32_t a, uint32_t b) { return (uint64_t(a) * b) >> 32; }

inline uint32_t LeadingZeros(uint32_t value) {
	psyqo::GTE::write<psyqo::GTE::Register::LZCS, psyqo::GTE::Safe>(value);
	return psyqo::GTE::readRaw<psyqo::GTE::Register::LZCR>();
}

// how strong a light still is at a distance, 1 - distance / radius. `invSqrt` and `halfShift` are for turning a vector
// of that length into a direction, see `Direction`
struct LightFade {
	uint32_t halfShift;
	uint32_t invSqrt;
	int32_t amount; // 4096 right at the light. 0 or less when it's out of reach

	// `distanceSq` can't be 0, and has to be less than MAX_LIGHT_RADIUS squared
	LightFade(uint32_t distanceSq, uint32_t invRadius) {
		// shift it up by an even amount so it's always inside of the table. half of that is how much the root is
		// shifted up
		const uint32_t shift = LeadingZeros(distanceSq) & ~1;
		const uint32_t scaledSq = distanceSq << shift;
		halfShift = shift >> 1;
		invSqrt = c_invSqrt[(scaledSq >> 25) - INV_SQRT_FIRST];
		amount = 4096 - int32_t((MulHigh(scaledSq, invSqrt) * invRadius) >> (halfShift + 8));
	}

	static uint32_t InvRadius(int32_t radius) { return (1u << 22) / radius; }

	// one axis of the normalised direction, 4096 is 1.0
	int32_t Direction(int32_t axis) const { return (axis * (1 << halfShift) * int32_t(invSqrt)) >> 18; }
};
