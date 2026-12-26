/* Steps in working out the fog of a view, after the fogs of the clusters are blended: keeping the values
   in their ranges, the effect of how deep the viewer is in the plane fog, and the choice of how to draw
   it all. */

#ifndef FOG_STATE_H
#define FOG_STATE_H

#include "real_math_types.h"
#include "layout_checks.h"

/* How the fog of a view is drawn */
enum e_fog_mode
{
	_fog_mode_none = 0,
	_fog_mode_layers = 1,  /* either or both of the first two layers */
	_fog_mode_flat = 2,  /* the third layer alone */
	_fog_mode_plane = 3,
	/* The viewer is so deep in the plane fog that it is drawn in the place of a layer. */
	_fog_mode_plane_as_first_layer = 4,
	_fog_mode_plane_as_second_layer = 5,
};

/* The fog of a view, which the renderer copies into g_frame_storage. The amounts go from 0 to 1. The third layer has
   no distances. flat_color is the color of the plane fog and the third layer together. covers_sky means that the fog is also drawn over the sky. plane_viewer_depth is how deep the viewer is
   in the plane fog, from 0 to 1, and layers_fraction the share that the first two layers keep beside it. The plane blend
   is what the fogs of the clusters mix into the plane fog. */
struct s_fog_state
{
	long fog_mode;
	color3f background_color;
	byte is_sky_visible;
	bool covers_sky;
	byte field_12[2];
	real far_clip_distance;
	bool has_far_clip;
	byte field_19[3];
	color3f first_layer_color;
	real first_layer_amount, first_layer_start, first_layer_end;
	color3f second_layer_color;
	real second_layer_amount, second_layer_start, second_layer_end;
	color3f third_layer_color;
	real third_layer_amount;
	color3f flat_color;
	real flat_amount;
	long sheets_tag_index;
	color3f sheet_color;
	color3f secondary_sheet_color;
	real minimum_sheet_amount, maximum_sheet_amount;
	real sheet_start_distance, sheet_end_distance;
	bool draws_sheets_early;
	byte field_99[3];
	long plane_tag_index;
	color3f plane_color;
	real plane_amount;
	real plane_full_distance;  /* where the fog is full, along the view and below the plane */
	real plane_full_depth;
	real fade_start_distance, fade_end_distance;
	bool uses_fallback_fade;
	byte field_c1[3];
	real height_offset_scale;
	color3f plane_blend_color;
	real plane_blend_amount, plane_blend_offset, plane_blend_weight;
	real gamma_weight;
	real brightness_threshold;
	real bloom_strength;
	real target_gamma;
	dword flags;  /* k_fog_without_ (fog_records.h) */
	plane3f plane;
	bool has_plane;
	byte unknown105[3];
	real plane_distance;
	real plane_viewer_depth;
	real plane_start_distance;
	bool draws_layers_with_plane;
	byte field_115[3];
	real layers_fraction;
	real first_layer_priority;
};

CHECK_SIZE(s_fog_state, 0x120);
CHECK_OFFSET(s_fog_state, sheets_tag_index, 0x6c);
CHECK_OFFSET(s_fog_state, plane_color, 0xa0);
CHECK_OFFSET(s_fog_state, plane_viewer_depth, 0x10c);
CHECK_OFFSET(s_fog_state, plane_start_distance, 0x110);
CHECK_OFFSET(s_fog_state, layers_fraction, 0x118);

/* Limits the colors, amounts and distances of the fog sheets, and clears them if they do not show. */
void __fastcall fog_state_validate_sheets(s_fog_state *fog);

/* Chooses how to draw the fog, an e_fog_mode. */
long __fastcall fog_state_choose_mode(s_fog_state *fog);

/* Clears the fogs that the flags switch off and limits the colors, amounts and distances of the others. */
void __fastcall fog_state_validate_layers(s_fog_state *fog);

/* Depth blends the sheet settings and mixes plane fog with the third layer. */
void __fastcall fog_state_blend_by_plane_depth(
	point3f const *point, long cluster_index, s_fog_state *fog, bool fills_cluster);

#endif
