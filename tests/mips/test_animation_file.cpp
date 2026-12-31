#include "animation/animation_manager.hh"
#include "mesh/skeleton/skeleton.hh"

#include <psyqo/alloc.h>
#include <third_party/snitch/snitch_all.hpp>

// puts an ANIMBIN file together, see docs-site/docs/guides/animbin.md for what goes in it
struct FileWriter {
	uint8_t bytes[512];
	size_t size = 0;

	template <typename T> void Add(T value) {
		__builtin_memcpy(bytes + size, &value, sizeof(T));
		size += sizeof(T);
	}

	void AddText(const char* text, size_t length) {
		for (size_t i = 0; i < length; i++) {
			Add<char>(*text);
			text += *text ? 1 : 0;
		}
	}

	void Header(uint8_t numAnimations) {
		AddText("ANIMBIN", 7);
		Add<uint8_t>(1);
		Add<uint8_t>(numAnimations);
	}

	void AnimationHeader(const char* name, uint32_t flags, uint16_t length, uint16_t tracks, uint16_t markers) {
		AddText(name, 32);
		Add<uint32_t>(flags);
		Add<uint16_t>(length);
		Add<uint16_t>(tracks);
		Add<uint16_t>(markers);
	}

	void TrackHeader(uint8_t joint, uint16_t keys) {
		Add<uint8_t>(0);
		Add<uint8_t>(joint);
		Add<uint16_t>(keys);
	}

	void RotationKey(uint16_t frame, int16_t w, int16_t x, int16_t y, int16_t z) {
		Add<uint16_t>(frame);
		Add<uint8_t>(KeyType::ROTATION);
		Add<int16_t>(w);
		Add<int16_t>(x);
		Add<int16_t>(y);
		Add<int16_t>(z);
	}
};

static FileWriter s_file;

static void WriteTwoAnimations(void) {
	s_file = {};
	s_file.Header(2);

	s_file.AnimationHeader("walk", 1, 30, 2, 1);
	s_file.TrackHeader(0, 2);
	s_file.RotationKey(0, 4096, 0, 0, 0);
	s_file.RotationKey(29, -2896, 1, -2, 2896);
	s_file.TrackHeader(3, 1);
	s_file.Add<uint16_t>(7);
	s_file.Add<uint8_t>(KeyType::TRANSLATION);
	s_file.Add<int32_t>(128);
	s_file.Add<int32_t>(-256);
	s_file.Add<int32_t>(5);
	s_file.AddText("step", 32);
	s_file.Add<uint16_t>(14);

	// a name that uses all of its 32 bytes has no zero after it
	s_file.AnimationHeader("abcdefghijklmnopqrstuvwxyz012345", 0, 12, 1, 0);
	s_file.TrackHeader(1, 1);
	s_file.RotationKey(0, 0, 4096, 0, 0);
}

TEST_CASE("ReadAnimationBin reads every part of a file") {
	WriteTwoAnimations();
	auto* bin = ReadAnimationBin(s_file.bytes, s_file.size);
	REQUIRE(bin != nullptr);
	REQUIRE(bin->numAnimations == 2);

	const auto& walk = bin->animations[0];
	CHECK(walk.name == "walk");
	CHECK(walk.flags == 1);
	CHECK(walk.length == 30);
	REQUIRE(walk.numTracks == 2);
	CHECK(walk.tracks[0].jointId == 0);
	REQUIRE(walk.tracks[0].numKeys == 2);
	CHECK(walk.tracks[0].keys[1].frame == 29);
	Quaternion rotation = walk.tracks[0].keys[1].rotation;
	CHECK(rotation.w.value == -2896);
	CHECK(rotation.x.value == 1);
	CHECK(rotation.y.value == -2);
	CHECK(rotation.z.value == 2896);
	CHECK(walk.tracks[1].jointId == 3);
	CHECK(walk.tracks[1].keys[0].frame == 7);
	CHECK(walk.tracks[1].keys[0].keyType == KeyType::TRANSLATION);
	CHECK(walk.tracks[1].keys[0].translation.x == 128);
	CHECK(walk.tracks[1].keys[0].translation.y == -256);
	CHECK(walk.tracks[1].keys[0].translation.z == 5);
	REQUIRE(walk.numMarkers == 1);
	CHECK(walk.markers[0].name == "step");
	CHECK(walk.markers[0].frame == 14);

	const auto& other = bin->animations[1];
	CHECK(other.name == "abcdefghijklmnopqrstuvwxyz012345");
	CHECK(other.flags == 0);
	REQUIRE(other.numTracks == 1);
	Quaternion otherRotation = other.tracks[0].keys[0].rotation;
	CHECK(otherRotation.x.value == 4096);

	psyqo_free(bin);
}

TEST_CASE("ReadAnimationBin refuses a file that is cut short, wherever that is") {
	WriteTwoAnimations();
	int32_t loaded = 0;
	for (size_t size = 0; size < s_file.size; size++) {
		loaded += ReadAnimationBin(s_file.bytes, size) != nullptr;
	}
	CHECK(loaded == 0);
}

TEST_CASE("ReadAnimationBin refuses what isn't an ANIMBIN or goes over a limit") {
	WriteTwoAnimations();
	s_file.bytes[0] = 'X';
	CHECK(ReadAnimationBin(s_file.bytes, s_file.size) == nullptr);

	s_file = {};
	s_file.Header(MAX_ANIMATIONS + 1);
	CHECK(ReadAnimationBin(s_file.bytes, sizeof(s_file.bytes)) == nullptr);

	s_file = {};
	s_file.Header(1);
	s_file.AnimationHeader("tracks", 0, 1, MAX_TRACKS + 1, 0);
	CHECK(ReadAnimationBin(s_file.bytes, sizeof(s_file.bytes)) == nullptr);

	s_file = {};
	s_file.Header(1);
	s_file.AnimationHeader("keys", 0, 1, 1, 0);
	s_file.TrackHeader(0, MAX_KEYS + 1);
	CHECK(ReadAnimationBin(s_file.bytes, sizeof(s_file.bytes)) == nullptr);
}

TEST_CASE("PlayAnimation leaves out tracks for bones the skeleton doesn't have") {
	static Skeleton skeleton;
	skeleton = Skeleton{};
	skeleton.numBones = 1;

	WriteTwoAnimations();
	auto* bin = ReadAnimationBin(s_file.bytes, s_file.size);
	REQUIRE(bin != nullptr);
	SkeletonController controller;
	controller.SetAnimation(&skeleton, &bin->animations[1]); // only moves bone 1
	controller.PlayAnimation(&skeleton, 1);
	CHECK(skeleton.bones[1].localRotation.x.value == 0);
	CHECK(skeleton.animationCurrentFrame == 1);
	psyqo_free(bin);
}
