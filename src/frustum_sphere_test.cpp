// @flags /O2 /arch:SSE /Gr
/* The visibility search uses the bounds and six planes of a view frustum to rule out spheres and
   the sides and far plane to test containment. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "frustum_sphere_test.h"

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
	plane3f planes[6];
};

// Returns 0 if the bounds or any plane exclude the sphere. Otherwise, 2 means the sphere lies strictly
// inside the four sides and the far plane, even if it crosses the near plane. A result of 1 means
// possible contact, including tangency to a side or the far plane.
// @retail 0x181800
long frustum_classify_sphere(s_sphere_frustum const *frustum, point3f const *center, real radius)
{
	s_frustum_bounds const &bounds = frustum->bounds;
	if (center->x - radius > bounds.x1)
	{
		return 0;
	}
	if (center->y - radius > bounds.y1)
	{
		return 0;
	}
	if (center->z - radius > bounds.z1)
	{
		return 0;
	}
	if (bounds.x0 > center->x + radius)
	{
		return 0;
	}
	if (bounds.y0 > radius + center->y)
	{
		return 0;
	}
	if (bounds.z0 > radius + center->z)
	{
		return 0;
	}

	real distance0 = plane_distance_to_point(&frustum->planes[0], center);
	if (distance0 > radius)
	{
		return 0;
	}
	real distance1 = plane_distance_to_point(&frustum->planes[1], center);
	if (distance1 > radius)
	{
		return 0;
	}
	real distance2 = plane_distance_to_point(&frustum->planes[2], center);
	if (distance2 > radius)
	{
		return 0;
	}
	real distance3 = plane_distance_to_point(&frustum->planes[3], center);
	if (distance3 > radius)
	{
		return 0;
	}
	if (plane_distance_to_point(&frustum->planes[4], center) > radius)
	{
		return 0;
	}
	real distance5 = plane_distance_to_point(&frustum->planes[5], center);
	if (distance5 > radius)
	{
		return 0;
	}
	return distance0 < -radius && distance1 < -radius && distance2 < -radius && distance3 < -radius && distance5 < -radius ? 2 : 1;
}
