/* A shared buffer for the pose of one object, a rotation, a position and a scale for each of up to 255 nodes.
   object_transforms.cpp uses it when the object has no stored pose and when sampling extra animation
   layers on a copy of a unit's pose. */

#ifndef SCRATCH_POSE_H
#define SCRATCH_POSE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "animation_graph_lookups.h"

/* Object poses use rigid_transform_scaled. Animation layers read the same node as
   real_quaternion_transform in quaternion_and_segment_math.h. */
struct rigid_transform_scaled
{
	quaternionf rotation;
	point3f position;
	real scale;
};

/* Scratch pose shared by the objects whose node matrices are being built. */
struct s_scratch_pose
{
	rigid_transform_scaled orientations[k_animation_node_limit];
};

CHECK_OFFSET(s_scratch_pose, orientations, 0x0);
CHECK_SIZE(s_scratch_pose, 0x1fe0);

extern __declspec(align(16)) s_scratch_pose g_scratch_pose;

#endif
