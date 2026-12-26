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

/* Returns 0 if excluded, 1 for possible contact and 2 if strictly inside the sides and far plane.
   Touching a side or the far plane counts as contact. Crossing the near plane alone still allows 2. */
long __fastcall frustum_classify_sphere(s_sphere_frustum const *frustum, point3f const *center, real radius);

#endif
