// @flags /O2 /arch:SSE /Gr
/* Clips a polygon against a plane, projects points by leaving out one coordinate and restores
   that coordinate from the plane. Also normalizes a vector or substitutes a fallback if it is too short. */

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>
#include <string.h>
#include <xtl.h>
#include "vector_magnitudes.h"

#define k_real_epsilon 0.0001f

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
