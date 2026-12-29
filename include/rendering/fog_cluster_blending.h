/* Blends fog from nearby clusters as the camera moves and accumulates settings for fog sheets.
   Skies can add a third fog layer. */

#ifndef FOG_CLUSTER_BLENDING_H
#define FOG_CLUSTER_BLENDING_H

union point3f;
union vector3f;
struct s_fog_state;
struct s_fog_sheet_accumulator;

/* Blends the fogs of the clusters near view_position into result. The caller clears result and sets
   sheets_tag_index to NONE first. Fields without a contribution keep their initial values.
   A cluster is a region of the level. Its fog's weight falls from 1 at zero distance to 0 at the blend distance.
   Only clusters without a fog entry sample their sky along view_direction.
   Only scenario entries tint plane fog. Only the viewer's own entry supplies the layer flags. */
void __fastcall fog_state_blend_clusters(
	long view_cluster_index, point3f const *view_position, vector3f const *view_direction,
	s_fog_state *result);

/* Adds one fog sheet's two RGB colors, amounts and distances to the weighted sums. A fog sheet is a
   texture that drifts over the view. The weight is limited to 0 through 1 and added to the total weight.
   accumulator->remaining starts at 1 and is multiplied by one minus each weight. */
void __fastcall fog_accumulate_sheet_settings(
	const real *sheet_color, const real *secondary_sheet_color, real minimum_amount, real maximum_amount,
	real start_distance, real end_distance, real blend_weight, s_fog_sheet_accumulator *accumulator);

#endif
