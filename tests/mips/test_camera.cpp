#include "helpers/world_space.hh"
#include "render/camera.hh"

#include <psyqo/gte-math.hh>
#include <third_party/snitch/snitch_all.hpp>

using namespace psyqo::fixed_point_literals;
using namespace psyqo::trig_literals;

// how far the camera looks away from the target, as the largest component of the difference between the two directions
static psyqo::FixedPoint<> LookError(Camera& camera, const psyqo::Vec3& target) {
	auto toTarget = target - camera.pos();
	psyqo::GteMath::normalizeVec3(&toTarget);
	auto difference = toTarget - camera.forwardVector();
	return eastl::max(difference.x.abs(), eastl::max(difference.y.abs(), difference.z.abs()));
}

TEST_CASE("Follow camera keeps looking at its target all the way around") {
	psyqo::Vec3 target = {0.5_ws, -1.0_ws, 3.0_ws};
	// 0.5_ws is a metre, about as close as a follow camera gets
	const psyqo::FixedPoint<> distances[] = {0.5_ws, 1.0_ws, 3.0_ws};
	const psyqo::Angle heights[] = {-0.21_pi, 0, 0.21_pi};

	for (auto distance : distances) {
		for (auto height : heights) {
			Camera camera;
			camera.SetFollow(&target, distance);
			psyqo::FixedPoint<> worst = 0;
			for (int32_t turn = -32; turn < 32; turn++) {
				psyqo::Angle y = 0;
				y.value = turn * 32; // a full turn is 2048
				camera.SetOrbitAngle({height, y, 0});
				camera.Process(1);
				worst = eastl::max(worst, LookError(camera, target));
			}

			CAPTURE(distance.value, height.value, worst.value);
			CHECK(worst < 0.01_fp);
		}
	}
}

TEST_CASE("LookAt works from right next to the target") {
	const psyqo::Vec3 target = {0.5_ws, -1.0_ws, 3.0_ws};
	psyqo::FixedPoint<> worst = 0;

	// every position within 6 units, the one exactly on the target included
	for (int32_t x = -6; x <= 6; x++) {
		for (int32_t y = -6; y <= 6; y++) {
			for (int32_t z = -6; z <= 6; z++) {
				auto pos = target;
				pos.x.value += x;
				pos.y.value += y;
				pos.z.value += z;
				Camera camera(pos);
				camera.LookAt(&target);

				// straight up or down has no right axis, so the camera stays as it was
				if (x != 0 || z != 0) {
					worst = eastl::max(worst, LookError(camera, target));
				}
			}
		}
	}

	CAPTURE(worst.value);
	CHECK(worst < 0.01_fp);
}
