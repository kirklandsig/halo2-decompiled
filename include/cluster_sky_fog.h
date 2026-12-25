/* Selects a sky for a cluster and blends its fog layers for the current view direction. */

#ifndef CLUSTER_SKY_FOG_H
#define CLUSTER_SKY_FOG_H

struct s_palette_owner;
union vector3f;
struct s_fog_accumulator;

/* Returns the fog sky tag and writes its scenario slot to palette_index. */
long __fastcall cluster_choose_fog_sky(s_palette_owner const *owner, long *palette_index);

/* Weights the first sample on each side of each direction by its angle to the view. */
void __fastcall sky_get_fog_for_direction(
	long tag_index, vector3f const *view_direction, s_fog_accumulator *first, s_fog_accumulator *second,
	s_fog_accumulator *third);

#endif
