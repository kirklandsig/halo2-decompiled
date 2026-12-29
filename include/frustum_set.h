/* Testing a sphere against the view frustums for one visible cluster across all cameras. */

#ifndef FRUSTUM_SET_H
#define FRUSTUM_SET_H

#include "base_definitions.h"

struct s_visible_cluster_collection;
union point3f;

/* Returns true if the bounds and planes of any frustum for this visible cluster cannot rule out contact
   with the sphere. contained means the sphere lies strictly inside the sides and far plane of such a
   frustum. It may cross the near plane.
   set holds the visible clusters (visible_clusters.h). cluster_position is the cluster's place among
   them, not its index in the level. */
bool __fastcall frustum_set_test_sphere(
	s_visible_cluster_collection const *set, long cluster_position, point3f const *center, real radius,
	bool *contained);

#endif
