#pragma once

#include <psyqo/fixed-point.hh>
#include <psyqo/primitives/common.hh>
#include <psyqo/vector.hh>

static constexpr uint8_t MAX_POINT_LIGHTS_PER_OBJECT =
	3; // how many point lights will affect an object during rendering, and as many advanced ones on top of that

struct PointLight {
	psyqo::Vec3 pos = {};
	psyqo::FixedPoint<> radius = 0;
	psyqo::Color colour = {};
	bool active = false;
	// lights each corner of a face on its own rather than the whole object at once, see `vertex_lighting.hh`
	bool advanced = false;
};
