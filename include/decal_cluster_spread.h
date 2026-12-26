/* Linking a decal across clusters and packing its texture coordinates and brightness for drawing. */

#ifndef DECAL_CLUSTER_SPREAD_H
#define DECAL_CLUSTER_SPREAD_H

#include "base_definitions.h"

struct s_collision_test_result;
union vector3f;

/* Floods from the hit cluster using a sphere centered at the hit. Links copies for other clusters until
   allocation fails. A missing cluster or zero radius leaves the original alone. */
void __stdcall decal_spread_to_clusters(
	s_collision_test_result const *placement, real radius_squared, long decal_index);

/* Packs i into the low 11 bits, j into the next 11 and k into the top 10. Clamps each component to
   [-1, 1], scales it and rounds down to a signed integer. */
dword __fastcall vector3d_pack(vector3f const *vector);

#endif
