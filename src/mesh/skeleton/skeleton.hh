/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "../../animation/animation.hh"
#include "../../quaternion.hh"
#include "psyqo/matrix.hh"
#include "psyqo/vector.hh"

static constexpr uint8_t MAX_BONES = 15;
static_assert(MAX_TRACKS == MAX_BONES, "an animation has a track for each bone, so raise MAX_TRACKS too");

struct SkeletonBoneMatrix {
	psyqo::Matrix33 rotationMatrix = {{{0, 0, 0}, {0, 0, 0}, {0, 0, 0}}};
	psyqo::Vec3 translation = {0, 0, 0};
};

struct SkeletonBone {
	int8_t id = -1;
	int8_t parent = -1;						 // -1 = root
	psyqo::Vec3 localPos = {0, 0, 0};		 // relative to parent
	Quaternion localRotation = {0, 0, 0, 0}; // relative to parent
	Quaternion initialLocalRotation = {0, 0, 0, 0};
	SkeletonBoneMatrix localMatrix = {{}}; // computed itself. to generate this see `GameObject::GenerateRotationMatrix`
	SkeletonBoneMatrix worldMatrix = {
		{}}; // computed from parent. to generate this see `GameObject::GenerateRotationMatrix`
	SkeletonBoneMatrix bindPose = {{}};		   // initial pose when the skeleton is loaded in
	SkeletonBoneMatrix bindPoseInverse = {{}}; // inverse bind pose matrix
	bool isDirty = true;					   // set by the animation to determine if we need to regenrate the above
	bool hasDoneBindPose = false;
	psyqo::Vec3 startPos = {0, 0, 0};
	psyqo::Vec3 endPos = {0, 0, 0};
};

struct Skeleton {
	uint8_t numBones = 0;
	uint16_t animationCurrentFrame = 0;
	Animation* animation = nullptr;
	uint32_t lastPlayedRender = 0;		// the last `Render` this moved forward in, so sharing it doesn't speed it up
	SkeletonBone bones[MAX_BONES] = {}; // keep this last, a copy only has memory for the bones it uses
};

// makes a copy that plays on its own from here, free it with `psyqo_free`
Skeleton* CopySkeleton(const Skeleton* skeleton);

class SkeletonController {
  public:
	void UpdateSkeletonBoneMatrices(Skeleton* skeleton);
	void MarkBonesClean(Skeleton* skeleton);

	// sets an animation that the renderer will automatically play each frame
	void SetAnimation(Skeleton* skeleton, Animation* animation);

	// stops the current animation, keeping the last frame. start an animation again with `SetAnimation`
	void ClearAnimation(Skeleton* skeleton);

	// called internally by the renderer, you don't need to touch this
	void PlayAnimation(Skeleton* skeleton, uint32_t deltaTime);
};
