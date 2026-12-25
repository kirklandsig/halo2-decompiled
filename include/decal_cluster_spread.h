/* Two steps in the making of a decal: it is copied to every cluster it reaches into, and the texture
   coordinates and the brightness of each of its vertices are packed into 32 bits. */

#ifndef DECAL_CLUSTER_SPREAD_H
#define DECAL_CLUSTER_SPREAD_H

#include "base_definitions.h"

struct s_cluster_query;
union vector3f;

/* The portal search lists up to 512 clusters including the starting cluster. Chains a copy of the decal
   into each other cluster reached by the sphere, stopping when no more records are available. */
void __stdcall decal_spread_to_clusters(s_cluster_query const *query, real radius_squared, long datum_index);

/* Packs a vector into 32 bits: i in the lowest 11, j in the next 11 and k in the upper 10. Each component
   is limited to -1 to 1 and stored as a signed number, rounded down. */
dword __fastcall vector3d_pack(vector3f const *vector);

#endif
