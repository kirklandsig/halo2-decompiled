// @flags /O2 /arch:SSE /Gr
/* The visibility search uses the bounds and six planes of a view frustum to rule out spheres and
   the sides and far plane to test containment. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "frustum_sphere_test.h"

enum
{
	_frustum_plane_left = 0,
	_frustum_plane_right,
	_frustum_plane_bottom,
	_frustum_plane_top,
	_frustum_plane_near,
	_frustum_plane_far,
	k_frustum_plane_count
};

enum
{
	_frustum_sphere_outside = 0,
	_frustum_sphere_intersecting,
	_frustum_sphere_contained
};

struct s_frustum_bounds
{
	real x0;
	real x1;
	real y0;
	real y1;
	real z0;
	real z1;
};

/* The s_view_frustum of frustum_projection.cpp. The planes are left, right, bottom, top, near and far, and
   their normals point outward. */
struct s_sphere_frustum
{
	byte unknown00[0x60];
	s_frustum_bounds bounds;
	plane3f planes[k_frustum_plane_count];
};

// Returns _frustum_sphere_outside if the bounds or any plane exclude the sphere. Otherwise,
// _frustum_sphere_contained means the sphere lies strictly inside the four sides and the far plane,
// even if it crosses the near plane, and _frustum_sphere_intersecting means possible contact,
// including tangency to a side or the far plane.
// @retail 0x181800
long frustum_classify_sphere(s_sphere_frustum const *frustum, point3f const *center, real radius)
{
	s_frustum_bounds const &bounds = frustum->bounds;
	if (center->x - radius > bounds.x1)
	{
		return _frustum_sphere_outside;
	}
	if (center->y - radius > bounds.y1)
	{
		return _frustum_sphere_outside;
	}
	if (center->z - radius > bounds.z1)
	{
		return _frustum_sphere_outside;
	}
	if (bounds.x0 > center->x + radius)
	{
		return _frustum_sphere_outside;
	}
	if (bounds.y0 > radius + center->y)
	{
		return _frustum_sphere_outside;
	}
	if (bounds.z0 > radius + center->z)
	{
		return _frustum_sphere_outside;
	}

	real left_distance = plane_distance_to_point(&frustum->planes[_frustum_plane_left], center);
	if (left_distance > radius)
	{
		return _frustum_sphere_outside;
	}
	real right_distance = plane_distance_to_point(&frustum->planes[_frustum_plane_right], center);
	if (right_distance > radius)
	{
		return _frustum_sphere_outside;
	}
	real bottom_distance = plane_distance_to_point(&frustum->planes[_frustum_plane_bottom], center);
	if (bottom_distance > radius)
	{
		return _frustum_sphere_outside;
	}
	real top_distance = plane_distance_to_point(&frustum->planes[_frustum_plane_top], center);
	if (top_distance > radius)
	{
		return _frustum_sphere_outside;
	}
	if (plane_distance_to_point(&frustum->planes[_frustum_plane_near], center) > radius)
	{
		return _frustum_sphere_outside;
	}
	real far_distance = plane_distance_to_point(&frustum->planes[_frustum_plane_far], center);
	if (far_distance > radius)
	{
		return _frustum_sphere_outside;
	}

	return left_distance < -radius && right_distance < -radius &&
		bottom_distance < -radius && top_distance < -radius && far_distance < -radius
		? _frustum_sphere_contained : _frustum_sphere_intersecting;
}
