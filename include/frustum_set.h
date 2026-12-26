/* Testing a sphere against the view frustums for one visible cluster across all cameras. */

#ifndef FRUSTUM_SET_H
#define FRUSTUM_SET_H

#include "base_definitions.h"

struct s_frustum_set_view;
union point3f;

/* Returns true if any frustum for this visible cluster passes the sphere test. contained means the sphere
   lies strictly inside the sides and far plane of a passing frustum. It may cross the near plane. */
bool __fastcall frustum_set_test_sphere(
	s_frustum_set_view const *set, long cluster_position, point3f const *center, real radius,
	bool *contained);

#endif
