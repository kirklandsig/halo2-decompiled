// @flags /O2 /arch:SSE /Gr
/* Bends a chain of two bones, such as an arm, so that its end reaches a target. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_products.h"
#include <math.h>
#include <xtl.h>
#include "vector_magnitudes.h"

#define k_real_epsilon 0.0001f
#define k_two_bone_maximum_reach_fraction 0.98f

static inline real distance_squared(point3f const *a, point3f const *b)
{
	real dx = a->x - b->x;
	real dy = a->y - b->y;
	real dz = a->z - b->z;

	return dz * dz + dy * dy + dx * dx;
}

/* Bends both bones in the plane through the root, the old middle joint and the target. The end takes
   the target transform. The caller's target is pulled in to at most 98% of the combined bone length.
   Nothing changes if either bone or the root-to-target distance has squared length at most 0.0001. */
// @retail 0x120220
void two_bone_chain_reach_target(
	transform4x3f *target,
	transform4x3f *end,
	transform4x3f *root,
	transform4x3f *mid)
{
	real mid_root_squared = distance_squared(&mid->position, &root->position);
	real end_mid_squared = distance_squared(&end->position, &mid->position);
	real root_target_squared = distance_squared(&root->position, &target->position);

	if (mid_root_squared > k_real_epsilon && end_mid_squared > k_real_epsilon && root_target_squared > k_real_epsilon)
	{
		real mid_root = (real)sqrt(mid_root_squared);
		real end_mid = (real)sqrt(end_mid_squared);
		real root_target = (real)sqrt(root_target_squared);

		/* Build directions in the bend plane: from root to target, and perpendicular toward the old joint. */
		vector3f to_mid;
		to_mid.i = mid->position.x - root->position.x;
		to_mid.j = mid->position.y - root->position.y;
		to_mid.k = mid->position.z - root->position.z;

		real inverse = 1.f / root_target;
		vector3f target_direction;
		target_direction.i = (target->position.x - root->position.x) * inverse;
		target_direction.j = (target->position.y - root->position.y) * inverse;
		target_direction.k = (target->position.z - root->position.z) * inverse;

		vector3f plane_normal;
		cross3f_staged(&target_direction, &to_mid, &plane_normal);
		vector3f_normalize_get_length(&plane_normal);

		vector3f bend_direction;
		cross3f_staged(&plane_normal, &target_direction, &bend_direction);

		/* Pull the target inside the combined bone length so the chain keeps a bend. */
		real limit = (end_mid + mid_root) * k_two_bone_maximum_reach_fraction;
		if (root_target > limit)
		{
			target->position.x = limit * target_direction.i + root->position.x;
			target->position.y = limit * target_direction.j + root->position.y;
			target->position.z = limit * target_direction.k + root->position.z;
			root_target = limit;
		}

		/* Solve the bone triangle for the middle joint's distance along and perpendicular to the target line. */
		real along = (root_target * root_target + mid_root * mid_root - end_mid * end_mid) / (root_target * 2.f);
		real remaining = root_target - along;
		real height_squared = mid_root * mid_root - along * along;
		real height;
		if (height_squared >= k_real_epsilon)
			height = (real)sqrt(height_squared);
		else
			height = 0.f;

		/* Aim the root bone at the solved middle joint and place the joint at its end. */
		vector3f *mid_left = &mid->left;
		vector3f *root_forward = &root->forward;
		vector3f *root_left = &root->left;
		vector3f *root_up = &root->up;

		root_forward->i = along * target_direction.i + bend_direction.i * height;
		root_forward->j = along * target_direction.j + bend_direction.j * height;
		root_forward->k = along * target_direction.k + bend_direction.k * height;
		vector3f_normalize_get_length(root_forward);

		cross3f_staged(root_forward, root_left, &root->up);
		vector3f_normalize_get_length(root_up);

		cross3f_staged(root_up, root_forward, root_left);

		point3f new_mid;
		new_mid.x = root->position.x;
		new_mid.x += root_forward->i * mid_root;
		new_mid.y = root->position.y;
		new_mid.y += root_forward->j * mid_root;
		new_mid.z = root->position.z;
		new_mid.z += root_forward->k * mid_root;

		/* Aim the second bone from the new middle joint to the target, then commit both joints. */
		vector3f *mid_up = &mid->up;
		vector3f *mid_forward = &mid->forward;

		mid_forward->i = remaining * target_direction.i - bend_direction.i * height;
		mid_forward->j = remaining * target_direction.j - bend_direction.j * height;
		mid_forward->k = remaining * target_direction.k - bend_direction.k * height;
		vector3f_normalize_get_length(mid_forward);

		cross3f_staged(mid_forward, mid_left, &mid->up);
		vector3f_normalize_get_length(mid_up);

		cross3f_staged(mid_up, mid_forward, mid_left);

		mid->position = new_mid;
		*end = *target;
	}
}
