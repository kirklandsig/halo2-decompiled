// @flags /O2 /arch:SSE /Gr
/* Tells how a sphere lies to a view frustum, the part of space that a camera sees. The visibility search asks this.
   The box around the frustum and all six of its planes can rule a sphere out. Only the four sides and the far plane
   count when it asks whether the sphere lies wholly inside. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "visible_clusters.h"
#include "frustum_sphere_test.h"

/* The box around the frustum: the lowest and the highest x, y and z. */
struct s_frustum_bounds
{
	real x0;
	real x1;
	real y0;
	real y1;
	real z0;
	real z1;
};

/* Only the bounds and planes of s_view_volume are needed here. The six named bounds
   follow the same order as in s_view_frustum. */
struct s_sphere_frustum
{
	byte unknown00[offsetof(s_view_volume, bounds)];
	s_frustum_bounds bounds;
	plane3f planes[k_view_volume_plane_count];
};
CHECK_OFFSET(s_sphere_frustum, planes, offsetof(s_view_volume, planes));

// Returns _frustum_sphere_outside if the bounds or any plane exclude the sphere. Otherwise,
// _frustum_sphere_contained means the sphere lies strictly inside the four sides and the far plane,
// even if it crosses the near plane, and _frustum_sphere_intersecting means possible contact,
// including tangency to a side or the far plane.
// @retail 0x181800
long frustum_classify_sphere(s_sphere_frustum const *frustum, point3f const *center, real radius)
{
	// Reject spheres that miss the box around the view.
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

	// Any one plane can put the whole sphere out of view.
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

	// Only the sides and far plane count for containment.
	return left_distance < -radius && right_distance < -radius &&
		bottom_distance < -radius && top_distance < -radius && far_distance < -radius
		? _frustum_sphere_contained : _frustum_sphere_intersecting;
}
