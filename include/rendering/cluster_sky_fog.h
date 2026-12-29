/* Selects a sky for a cluster and blends its fog layers for the current view direction. */

#ifndef CLUSTER_SKY_FOG_H
#define CLUSTER_SKY_FOG_H

struct s_level_cluster;
union vector3f;
struct s_fog_accumulator;

/* Chooses the sky that supplies the fog of a cluster.
   Returns its tag and writes its scenario slot, or NONE for both if no sky is selected.
   An explicit fog slot in range wins even if its tag is NONE. An out-of-range slot goes straight
   to the structure fallback, the sky that the scenario names for the loaded structure.
   Only a fog slot of NONE lets the visible sky try first, and that sky
   must allow use as a default. */
long __fastcall cluster_choose_fog_sky(s_level_cluster const *cluster, long *sky_index);

/* Computes weighted fog sums for the sky's two distance layers and its color layer, in that order.
   Resets all three accumulators. For each sky light, considers only the first fog sample on each side,
   toward the light or toward the opposite side of the horizon. It weights the sample by view angle
   if the end angle exceeds the start angle.
   Adds base fog once after processing all the lights.
   The first two layers share the product of their remaining weights. The third
   uses its own. An absent base layer still adds its share to the total weight. The caller divides
   each sum by its total weight when positive. */
void __fastcall sky_get_fog_for_direction(
	long tag_index, vector3f const *view_direction, s_fog_accumulator *first, s_fog_accumulator *second,
	s_fog_accumulator *third);

#endif
