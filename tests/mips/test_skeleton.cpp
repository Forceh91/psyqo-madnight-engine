#include "core/object/gameobject.hh"
#include "madnight.hh"
#include "mesh/skeleton/skeleton.hh"

#include <psyqo/alloc.h>
#include <psyqo/fixed-point.hh>
#include <psyqo/gte-math.hh>
#include <third_party/snitch/snitch_all.hpp>

using namespace psyqo::fixed_point_literals;

static Skeleton s_source;
static Animation s_walk;

static void SetUpSource(uint8_t numBones) {
	s_source = Skeleton{};
	s_source.numBones = numBones;
	for (uint8_t i = 0; i < numBones; i++) {
		s_source.bones[i].id = i;
		s_source.bones[i].parent = i - 1;
		s_source.bones[i].isDirty = false;
	}
}

TEST_CASE("CopySkeleton carries on from the same animation and frame") {
	SetUpSource(3);
	s_source.animation = &s_walk;
	s_source.animationCurrentFrame = 7;

	auto* copy = CopySkeleton(&s_source);
	REQUIRE(copy != nullptr);
	REQUIRE(copy != &s_source);
	CHECK(copy->numBones == 3);
	CHECK(copy->animation == &s_walk);
	CHECK(copy->animationCurrentFrame == 7);
	CHECK(copy->bones[2].id == 2);
	CHECK(copy->bones[2].parent == 1);
	psyqo_free(copy);
}

// the renderer only moves the verts of dirty bones, and the ones in the mesh have another pose
TEST_CASE("CopySkeleton marks the bones of the copy dirty and leaves the source alone") {
	SetUpSource(3);

	auto* copy = CopySkeleton(&s_source);
	REQUIRE(copy != nullptr);
	for (auto i = 0; i < 3; i++) {
		CHECK(copy->bones[i].isDirty);
		CHECK(!s_source.bones[i].isDirty);
	}
	psyqo_free(copy);
}

TEST_CASE("A copy plays its own animation") {
	SetUpSource(1);
	s_source.animation = &s_walk;
	s_source.animationCurrentFrame = 7;

	auto* copy = CopySkeleton(&s_source);
	REQUIRE(copy != nullptr);

	SkeletonController controller;
	controller.ClearAnimation(copy);
	CHECK(copy->animation == nullptr);
	CHECK(s_source.animation == &s_walk);
	CHECK(s_source.animationCurrentFrame == 7);
	psyqo_free(copy);
}

TEST_CASE("There is no copy without a skeleton") {
	CHECK(CopySkeleton(nullptr) == nullptr);

	auto* object =
		g_madnightEngine.m_gameObjectManager.CreateGameObject("no_mesh", {0, 0, 0}, GameObjectRotation{0, 0, 0});
	REQUIRE(object != nullptr);
	CHECK(object->skeleton() == nullptr);
	CHECK(object->activeSkeleton() == nullptr);
	g_madnightEngine.m_gameObjectManager.DestroyGameObject(object);
}

static Quaternion QuarterTurn(char axis) {
	const psyqo::FixedPoint<> s = 0.70710678_fp;
	return {s, axis == 'x' ? s : 0.0_fp, axis == 'y' ? s : 0.0_fp, axis == 'z' ? s : 0.0_fp};
}

TEST_CASE("A bone turns by its own rotation before its parent's") {
	SetUpSource(2);
	s_source.bones[0].localRotation = QuarterTurn('x');
	s_source.bones[1].localRotation = QuarterTurn('z');
	s_source.bones[0].isDirty = true;
	s_source.bones[1].isDirty = true;

	SkeletonController controller;
	controller.UpdateSkeletonBoneMatrices(&s_source);

	// x goes to y with the child's turn around z, then to z with the parent's turn around x
	psyqo::Vec3 turned;
	psyqo::GteMath::matrixVecMul3(s_source.bones[1].worldMatrix.rotationMatrix, {1.0_fp, 0, 0}, &turned);
	CAPTURE(turned.x.value, turned.y.value, turned.z.value);
	CHECK(turned.x.abs() < 0.01_fp);
	CHECK(turned.y.abs() < 0.01_fp);
	CHECK((turned.z - 1.0_fp).abs() < 0.01_fp);
}
