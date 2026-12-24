// @flags /O2 /arch:SSE /Gr
/* Geometry helpers in space: clipping a polygon against a plane, bending a chain of two bones to a target,
   and turning points in space into two coordinates and back by leaving out one axis. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_products.h"
#include <math.h>
#include <string.h>
#include <xtl.h>

#define k_real_epsilon 0.0001f

real vector3f_normalize_get_length(vector3f *v);

/* For each axis and side (axis * 2 + side, where side is 1 when the plane's normal points along the positive
   axis): the two coordinates that are kept, in order, and the axis that is left out. The order depends on the
   side, so that a polygon that is counterclockwise around its normal stays so in the two coordinates. */
extern short const g_projection_axis_order_table[6][3] =
{
	{ 2, 1, 0 },
	{ 1, 2, 0 },
	{ 0, 2, 1 },
	{ 2, 0, 1 },
	{ 1, 0, 2 },
	{ 0, 1, 2 },
};

/* Moves a point along a vector times a scale. The steps are written this way to match the original's code. */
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

/* The point where the edge from p0 to p1 crosses a plane that lies d0 from p0 and d1 from p1. */
PRIVATE inline void plane_edge_crossing(point3f const *p0, point3f const *p1, real d0, real d1, point3f *result)
{
	vector3f delta;
	vector3d_from_points3d(p0, p1, &delta);
	real t = d0 / (d0 - d1);
	point3f_offset_along_vector(result, p0, &delta, t);
}

/* Clips a polygon against a plane and returns the number of points written, at most maximum_count.
   keep_inside chooses the side the normal points to, else the other side stays. The cut lies the tolerance
   away from the plane, into the kept side, and a point is added where an edge crosses it. */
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

/* Bends the chain of root, middle and end node so that the end reaches the target: moves the middle node
   within the plane the chain already bends in, turns the forward axis of the root and of the middle node to
   the next node, and copies the target into the end node. A target farther away than 0.98 of the length of
   both bones is pulled in to that distance, also in the caller's copy. Nothing happens when a bone or the
   way to the target has almost no length. */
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

		vector3f to_mid;
		to_mid.i = mid->position.x - root->position.x;
		to_mid.j = mid->position.y - root->position.y;
		to_mid.k = mid->position.z - root->position.z;

		real inverse = 1.f / root_target;
		vector3f u;
		u.i = (target->position.x - root->position.x) * inverse;
		u.j = (target->position.y - root->position.y) * inverse;
		u.k = (target->position.z - root->position.z) * inverse;

		vector3f normal;
		cross3f_staged(&u, &to_mid, &normal);
		vector3f_normalize_get_length(&normal);

		vector3f e;
		cross3f_staged(&normal, &u, &e);

		real limit = (end_mid + mid_root) * 0.98f;
		if (root_target > limit)
		{
			target->position.x = limit * u.i + root->position.x;
			target->position.y = limit * u.j + root->position.y;
			target->position.z = limit * u.k + root->position.z;
			root_target = limit;
		}

		real along = (root_target * root_target + mid_root * mid_root - end_mid * end_mid) / (root_target * 2.f);
		real remaining = root_target - along;
		real height_squared = mid_root * mid_root - along * along;
		real height;
		if (height_squared >= k_real_epsilon)
			height = (real)sqrt(height_squared);
		else
			height = 0.f;

		vector3f *mid_left = &mid->left;
		vector3f *root_forward = &root->forward;
		vector3f *root_left = &root->left;
		vector3f *root_up = &root->up;

		root_forward->i = along * u.i + e.i * height;
		root_forward->j = along * u.j + e.j * height;
		root_forward->k = along * u.k + e.k * height;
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

		vector3f *mid_up = &mid->up;
		vector3f *mid_forward = &mid->forward;

		mid_forward->i = remaining * u.i - e.i * height;
		mid_forward->j = remaining * u.j - e.j * height;
		mid_forward->k = remaining * u.k - e.k * height;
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
real vector3f_normalize_or_default(vector3f *v, vector3f const *fallback)
{
	real m = (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);
	if (!(fabs(m) < k_real_epsilon))
	{
		real inv = 1.f / m;
		v->i = v->i * inv;
		v->j = inv * v->j;
		v->k = inv * v->k;
		return m;
	}
	*v = *fallback;
	return 0.f;
}

// Finds the point on the plane whose two coordinates point3f_project_along_axis gives with the same axis and
// side. The third coordinate is 0 when the plane runs almost along the axis.
// @retail 0x120790
inline real *plane_unproject_point(real const *plane, real const *point, short axis, byte side, real *out)
{
	short a = g_projection_axis_order_table[side + axis * 2][0];
	short b = g_projection_axis_order_table[side + axis * 2][1];

	out[a] = point[0];
	out[b] = point[1];
	out[axis] = fabs(plane[axis]) < k_real_epsilon ? 0.f : (plane[3] - plane[a] * point[0] - plane[b] * point[1]) / plane[axis];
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
