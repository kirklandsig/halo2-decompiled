// @flags /O2 /arch:SSE /Gr
/* Geometry helpers in space: clipping a polygon against a plane, bending a chain of two bones to a target,
   and turning points in space into two coordinates and back by leaving out one axis. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_products.h"
#include <math.h>
#include <string.h>
#include <xtl.h>
#include "render_light_setup.h"

#define k_real_epsilon 0.0001f
#define k_two_bone_maximum_reach_fraction 0.98f

enum
{
	_axis_x = 0,
	_axis_y = 1,
	_axis_z = 2
};

enum
{
	_plane_distance = 3
};

/* For each axis and side (axis * 2 + side, where side is 1 when the plane's normal points along the positive
   axis): the two coordinates that are kept, in order, and the axis that is left out. The order depends on the
   side, so that a polygon that is counterclockwise around its normal stays so in the two coordinates. */
extern short const g_projection_axis_order_table[6][3] =
{
	{ _axis_z, _axis_y, _axis_x },
	{ _axis_y, _axis_z, _axis_x },
	{ _axis_x, _axis_z, _axis_y },
	{ _axis_z, _axis_x, _axis_y },
	{ _axis_y, _axis_x, _axis_z },
	{ _axis_x, _axis_y, _axis_z },
};

/* Add the scaled vector to the point. The steps are written this way to match the original's code. */
PRIVATE __forceinline void point3f_offset_along_vector(point3f *result, point3f const *point, vector3f const *vector, real scale)
{
	real coordinate = vector->i * scale;
	coordinate += point->x;
	result->x = coordinate;
	coordinate = scale * vector->j;
	coordinate += point->y;
	result->y = coordinate;
	scale *= vector->k;
	result->z = scale + point->z;
}

/* Finds the crossing from the signed distances d0 and d1 of the endpoints to the cutting plane. */
PRIVATE inline void plane_edge_crossing(point3f const *p0, point3f const *p1, real d0, real d1, point3f *result)
{
	vector3f delta;
	vector3d_from_points3d(p0, p1, &delta);
	real t = d0 / (d0 - d1);
	point3f_offset_along_vector(result, p0, &delta, t);
}

/* Clips a polygon against a plane and returns the number of points written, at most maximum_count.
   With keep_inside, vertices stay at signed distances greater than or equal to tolerance. Otherwise
   they stay at distances strictly below -tolerance. Each crossing adds a point on the cut.
   Use separate input and output arrays. */
// @retail 0x11fc80
long polygon_clip_to_plane(
	plane3f const *plane,
	bool keep_inside,
	real tolerance,
	long point_count,
	point3f const *points,
	long maximum_count,
	point3f *out)
{
	long count = 0;

	if (point_count > 0)
	{
		real offset = keep_inside ? tolerance : 0.f - tolerance;
		point3f const *previous = &points[point_count - 1];
		real previous_distance = plane_distance_to_point(plane, previous);
		previous_distance -= offset;
		bool previous_inside = previous_distance >= 0.f;

		for (long i = 0; i < point_count; i++)
		{
			point3f const *current = &points[i];
			real distance = plane_distance_to_point(plane, current) - offset;
			bool inside = distance >= 0.f;

			if (inside != previous_inside)
			{
				if (count >= maximum_count)
					break;
				plane_edge_crossing(previous, current, previous_distance, distance, &out[count]);
				count++;
			}
			if (inside == keep_inside)
			{
				if (count >= maximum_count)
					break;
				out[count] = *current;
				count++;
			}
			previous = current;
			previous_distance = distance;
			previous_inside = inside;
		}
	}
	return count;
}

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

// Scales a vector to length 1 and returns its old length, or makes it the fallback and returns 0 when it is
// too short.
// @retail 0x1201a0
real vector3f_normalize_or_default(vector3f *vector, vector3f const *fallback)
{
	real length = (real)sqrt(vector->i * vector->i + vector->j * vector->j + vector->k * vector->k);
	if (!(fabs(length) < k_real_epsilon))
	{
		real inverse_length = 1.f / length;
		vector->i = vector->i * inverse_length;
		vector->j = inverse_length * vector->j;
		vector->k = inverse_length * vector->k;
		return length;
	}
	*vector = *fallback;
	return 0.f;
}

// Finds the point on the plane whose two coordinates point3f_project_along_axis gives with the same axis and
// side. The third coordinate is 0 when the plane runs almost along the axis.
// Use separate input and output points.
// @retail 0x120790
inline real *plane_unproject_point(real const *plane, real const *point, short axis, byte side, real *out)
{
	short first_axis = g_projection_axis_order_table[side + axis * 2][0];
	short second_axis = g_projection_axis_order_table[side + axis * 2][1];

	out[first_axis] = point[0];
	out[second_axis] = point[1];
	out[axis] = fabs(plane[axis]) < k_real_epsilon ? 0.f :
		(plane[_plane_distance] - plane[first_axis] * point[0] - plane[second_axis] * point[1]) / plane[axis];
	return out;
}

// Leaves out one axis of a point and writes the other two coordinates, in the order that
// g_projection_axis_order_table gives for the side.
// @retail 0x120810
real *point3f_project_along_axis(real const *point, short axis, byte side, real *out)
{
	long index = side + axis * 2;
	real x = point[g_projection_axis_order_table[index][0]];
	real y = point[g_projection_axis_order_table[index][1]];

	out[0] = x;
	out[1] = y;
	return out;
}
