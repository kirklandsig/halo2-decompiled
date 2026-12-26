/* Blends fog from nearby clusters as the camera moves and accumulates settings for fog sheets.
   Skies can add a third fog layer. */

#ifndef FOG_CLUSTER_BLENDING_H
#define FOG_CLUSTER_BLENDING_H

union point3f;
union vector3f;
struct s_fog_state;
struct s_weighted_accumulator;

/* Adds the nearby fogs to a cleared result. Weight falls from 1 at zero distance to 0 at the
   blend distance. Only clusters without a fog entry sample their sky along view_direction.
   Only scenario entries tint plane fog. Only the viewer's own entry supplies the layer flags. */
void __fastcall fog_state_blend_clusters(
	long view_cluster_index, point3f const *view_position, vector3f const *view_direction,
	s_fog_state *result);

/* Adds one fog sheet's two RGB colors, amounts and distances to the weighted sums.
   It limits the weight to [0, 1] and adds it to the total weight.
   The remainder starts at 1 and is multiplied by one minus each weight. */
void __fastcall fog_accumulate_layer_settings(
	const real *sheet_color, const real *secondary_sheet_color, real minimum_amount, real maximum_amount,
	real start_distance, real end_distance, real blend_weight, s_weighted_accumulator *accumulator);

#endif
