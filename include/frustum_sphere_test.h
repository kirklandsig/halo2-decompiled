/* The visibility search uses the bounds and six planes of a view frustum to rule out spheres and the sides
   and far plane to test containment. */

#ifndef FRUSTUM_SPHERE_TEST_H
#define FRUSTUM_SPHERE_TEST_H

#include "base_definitions.h"

enum
{
	_frustum_sphere_outside = 0,
	_frustum_sphere_intersecting,
	_frustum_sphere_contained
};

struct s_sphere_frustum;
union point3f;

/* The caller casts an s_view_volume (visible_clusters.h) to s_sphere_frustum const *.
   Returns _frustum_sphere_outside if the bounds or any plane exclude the sphere. Otherwise it returns
   _frustum_sphere_contained if the sphere lies strictly inside the sides and far plane, even if it
   crosses the near plane, or _frustum_sphere_intersecting for possible contact, including tangency. */
long __fastcall frustum_classify_sphere(s_sphere_frustum const *frustum, point3f const *center, real radius);

#endif
