/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "lighting.hh"
#include "../math/vector.hh"
#include "lights/point_light.hh"

#include <EASTL/fixed_vector.h>

#include "psyqo/fixed-point.hh"

bool Lighting::CreatePointLight(const psyqo::Vec3& pos, const psyqo::FixedPoint<>& radius, const psyqo::Color& colour,
								PointLight** pointLightOut, bool advanced) {

	if (pointLightOut) {
		*pointLightOut = nullptr;
	}

	int8_t ix = 0, freeIx = -1;
	for (const auto& light : m_pointLights) {
		if (light.active) {
			ix++;
			continue;
		}

		freeIx = ix;
		break;
	}

	if (freeIx == -1) {
		return false;
	}

	m_pointLights[freeIx] = PointLight{pos, radius, colour, true, advanced};
	if (pointLightOut) {
		*pointLightOut = &m_pointLights[freeIx];
	}

	return true;
}

bool Lighting::DestroyPointLight(PointLight*& light) {
	if (!light) {
		return false;
	}

	*light = {};
	light = nullptr;

	return true;
}

void Lighting::DestroyAllPointLights(void) {
	for (auto& light : m_pointLights) {
		light = {};
	}
}

bool Lighting::HasAdvancedPointLights(void) const {
	return eastl::any_of(m_pointLights.begin(), m_pointLights.end(),
						 [](const PointLight& light) { return light.active && light.advanced; });
}

eastl::fixed_vector<PointLight, MAX_POINT_LIGHTS_PER_OBJECT, false>
Lighting::FindPointLightsForPos(const psyqo::Vec3& pos, const int32_t& objectRadius, bool advanced) {
	eastl::fixed_vector<PointLight, MAX_POINT_LIGHTS_PER_OBJECT, false> out;
	eastl::fixed_vector<psyqo::FixedPoint<>, MAX_POINT_LIGHTS_PER_OBJECT, false> closestLights;

	for (const auto& light : m_pointLights) {
		if (!light.active || light.advanced != advanced) {
			continue;
		}

		// no point going further if the diff is bigger than the lights radius
		auto posDiff = light.pos - pos;
		auto radius = light.radius + psyqo::FixedPoint<>(objectRadius, psyqo::FixedPoint<>::RAW);
		if (posDiff.x.abs() > radius || posDiff.y.abs() > radius || posDiff.z.abs() > radius) {
			continue;
		}

		// now for the final check to see if its within radius
		auto posSq = DotProduct(posDiff, posDiff);
		auto radiusSq = radius * radius;
		if (posSq > radiusSq) {
			continue;
		}

		// not filled the list yet so we can push straight in
		if (!out.full()) {
			out.push_back(light);
			closestLights.push_back(posSq);
		} else {
			// otherwise we need to remove something once we know which the furthest away element is
			auto biggestPosSq = eastl::max_element(closestLights.begin(), closestLights.end());
			auto ix = biggestPosSq - closestLights.begin();

			// if this new possq is less than the largest known possq, replace it
			if (posSq < *biggestPosSq) {
				closestLights[ix] = posSq;
				out[ix] = light;
			}
		}
	}

	return out;
}
