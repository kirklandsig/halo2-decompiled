/* Steps in working out the fog of a view, after the fogs of the clusters are blended: keeping the values
   in their ranges, the effect of how deep the viewer is in the plane fog, and the choice of how to draw
   it all. */

#ifndef FOG_STATE_H
#define FOG_STATE_H

#include "real_math_types.h"
#include "layout_checks.h"

/* The last field gives the end distance for atmospheric layers and the depth of full fog below a plane. */
struct s_fog_layer
{
	color3f color;
	real intensity;
	real distance;
	real end_distance_or_depth;
};

/* The third layer contributes only color and intensity and shares its unused tail with the flat color. */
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
	union
	{
		s_fog_layer layers[3];
		struct
		{
			color3f first_layer_color;
			real first_layer_amount, first_layer_start, first_layer_end;
			color3f second_layer_color;
			real second_layer_amount, second_layer_start, second_layer_end;
			color3f third_layer_color;
			real third_layer_amount;
			color3f flat_color;
			real flat_amount;
		};
	};
	long sheets_tag_index;
	color3f sheet_color;
	color3f secondary_sheet_color;
	real minimum_sheet_amount, maximum_sheet_amount;
	real sheet_start_distance, sheet_end_distance;
	bool draws_sheets_early;
	byte field_99[3];
	long plane_tag_index;
	union
	{
		s_fog_layer plane_fog;
		struct
		{
			color3f plane_color;
			real plane_amount, plane_full_distance, plane_full_depth;
		};
	};
	real fade_start_distance, fade_end_distance;
	bool uses_fallback_fade;
	byte field_c1[3];
	real height_offset_scale;
	color3f plane_blend_color;
	real plane_blend_amount, plane_blend_offset, plane_blend_weight;
	real gamma_weight;
	byte field_e4[8];
	real target_gamma;
	dword flags;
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
CHECK_OFFSET(s_fog_state, plane_fog, 0xa0);
CHECK_OFFSET(s_fog_state, plane_viewer_depth, 0x10c);
CHECK_OFFSET(s_fog_state, plane_start_distance, 0x110);
CHECK_OFFSET(s_fog_state, layers_fraction, 0x118);

/* Limits the colors, amounts and distances of the fog sheets, and clears them if they do not show. */
void __fastcall fog_state_validate_sheets(s_fog_state *fog);

/* Mode 0 has no fog, 1 uses either or both of the first two layers, 2 uses the third alone and 3 uses
   plane fog. */
long __fastcall fog_state_choose_mode(s_fog_state *fog);

/* Clears the fogs that the flags switch off (bit 0 the first layer, bit 1 the second, bit 2 the plane fog)
   and limits the colors, amounts and distances of the others. */
void __fastcall fog_state_validate_layers(s_fog_state *fog);

/* Depth blends the sheet settings and mixes plane fog with the third layer. */
void __fastcall fog_state_blend_by_plane_depth(
	point3f const *point, long cluster_index, s_fog_state *fog, bool force);

#endif
