/* The visibility search uses the bounds and six planes of a view frustum to rule out spheres and the sides
   and far plane to test containment. */

#ifndef FRUSTUM_SPHERE_TEST_H
#define FRUSTUM_SPHERE_TEST_H

#include "base_definitions.h"

struct s_sphere_frustum;
union point3f;

/* Returns 0 if the bounds or any plane exclude the sphere. */
long __fastcall frustum_classify_sphere(s_sphere_frustum const *frustum, point3f const *center, real radius);

#endif
