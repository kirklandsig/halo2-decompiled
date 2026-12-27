/* Linking a decal across clusters and packing its texture coordinates and brightness for drawing. */

#ifndef DECAL_CLUSTER_SPREAD_H
#define DECAL_CLUSTER_SPREAD_H

#include "base_definitions.h"

struct s_collision_test_result;
union vector3f;

/* Links copies of the decal into other regions of the level, up to k_decal_cluster_limit
   regions in all. These regions are called clusters. Starting in the hit cluster, the search
   follows openings called portals that a sphere around the hit reaches.
   radius_squared is the greatest squared distance from the hit to a decal vertex before the
   instance transform. Stops if allocation fails. A missing cluster or zero radius leaves the
   original alone. */
void __stdcall decal_spread_to_clusters(
	s_collision_test_result const *placement, real radius_squared, long decal_index);

/* Packs i into the low 11 bits, j into the next 11 and k into the top 10. Clamps each component to
   [-1, 1], multiplies i and j by 1023.5 and k by 511.5, then rounds down to signed integers. */
dword __fastcall vector3d_pack(vector3f const *vector);

#endif
