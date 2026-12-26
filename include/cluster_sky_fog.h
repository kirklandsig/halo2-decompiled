/* Selects a sky for a cluster and blends its fog layers for the current view direction. */

#ifndef CLUSTER_SKY_FOG_H
#define CLUSTER_SKY_FOG_H

struct s_palette_owner;
union vector3f;
struct s_fog_accumulator;

/* Returns a sky tag and writes its scenario slot, or NONE for both if no sky is selected.
   An explicit fog slot wins even if its tag is NONE. Only an absent fog slot allows the visible
   sky as a default. The structure supplies the last fallback. */
long __fastcall cluster_choose_fog_sky(s_palette_owner const *cluster, long *sky_index);

/* Resets all three layers. Weights the first sample on each side of each direction by view angle
   and adds base fog. The first two layers share the product of their remaining weights. The third
   uses its own. The caller divides each sum by its total weight. */
void __fastcall sky_get_fog_for_direction(
	long tag_index, vector3f const *view_direction, s_fog_accumulator *first, s_fog_accumulator *second,
	s_fog_accumulator *third);

#endif
