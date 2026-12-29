/* How distance layers, flat fog and plane fog combine in one view and which passes draw them. */

#ifndef FOG_STATE_H
#define FOG_STATE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* How the fog of a view is drawn */
enum e_fog_mode
{
	_fog_mode_none = 0,
	_fog_mode_layers = 1,  /* either or both of the first two layers */
	_fog_mode_flat = 2,  /* the third layer alone */
	_fog_mode_plane = 3,  /* the fog that fills the space below a plane, or a whole cluster */
	/* The viewer is so deep in the plane fog that it is drawn in the place of a layer. */
	_fog_mode_plane_as_first_layer = 4,
	_fog_mode_plane_as_second_layer = 5,
};

/* s_view_context_storage and s_frame_storage show the fields each pass reads from this copy.
   Amounts range from 0 to 1 and distances are in world units. The third layer has no distance range.
   The sheets are fog textures that drift over the view (fog_sheets.h). */
struct s_fog_state
{
	long fog_mode; /* e_fog_mode */
	color3f background_color;
	byte is_sky_visible;
	bool covers_sky; /* Draw fog over the visible sky. */
	byte unknown12[2];
	real far_clip_distance; /* Used only when has_far_clip is set. */
	bool has_far_clip;
	byte unknown19[3];
	color3f first_layer_color;
	real first_layer_amount;
	real first_layer_start;
	real first_layer_end;
	color3f second_layer_color;
	real second_layer_amount;
	real second_layer_start;
	real second_layer_end;
	color3f third_layer_color;
	real third_layer_amount;
	color3f flat_color; /* Plane fog mixed with the third layer. */
	real flat_amount;
	long sheets_tag_index; /* NONE if no tag was chosen. A chosen tag can have zero coverage. */
	color3f sheet_color;
	color3f secondary_sheet_color;
	real minimum_sheet_amount;
	real maximum_sheet_amount;
	real sheet_start_distance;
	real sheet_end_distance;
	bool draws_sheets_early;
	byte unknown99[3];
	long plane_tag_index; /* NONE when no plane tag supplies the fog. */
	color3f plane_color;
	real plane_amount;
	real plane_full_distance;  /* where the fog is full, along the view and below the plane */
	real plane_full_depth;
	real fade_start_distance; /* Heights above the plane where the first two layers begin */
	real fade_end_distance;   /* and finish fading back in. */
	bool uses_fallback_fade;  /* Uses heights of 1023 and 1024 world units. */
	byte unknownc1[3];
	real height_offset_scale; /* Positive values bring the fog's start nearer as the viewer rises above the plane. */
	color3f plane_blend_color;
	real plane_blend_amount;
	real plane_blend_offset;
	real plane_blend_weight;
	real gamma_weight; /* From 0 to 1, also controls how much the fog changes the bloom settings. */
	real brightness_threshold;
	real bloom_strength;
	real target_gamma;
	dword flags;  /* The viewer's cluster can disable fog layers (fog_records.h) and hide water (0x10). */
	plane3f plane;
	bool has_plane;
	byte unknown105[3];
	real plane_distance; /* Signed distance from the viewer, negative inside. */
	real plane_viewer_depth; /* 0 at or above the plane, 1 at full depth. */
	real plane_start_distance; /* Distance from the viewer along the view direction where plane fog starts.
	                              Can be negative. */
	bool draws_layers_with_plane;
	byte unknown115[3];
	real layers_fraction; /* Share of the first two layers still visible beside plane fog. */
	real first_layer_priority; /* At 1 the first layer covers the second, at 0 the second covers the first. */
};

CHECK_SIZE(s_fog_state, 0x120);
CHECK_OFFSET(s_fog_state, sheets_tag_index, 0x6c);
CHECK_OFFSET(s_fog_state, plane_color, 0xa0);
CHECK_OFFSET(s_fog_state, plane_viewer_depth, 0x10c);
CHECK_OFFSET(s_fog_state, plane_start_distance, 0x110);
CHECK_OFFSET(s_fog_state, layers_fraction, 0x118);

/* Limits sheet colors, amounts and distances. Clears those values if the sheets do not show,
   leaving sheets_tag_index unchanged. */
void __fastcall fog_state_validate_sheets(s_fog_state *fog);

/* Returns an e_fog_mode. At full depth with the distance layers faded out, can move plane fog
   into an empty layer or one hidden behind opaque plane fog. This clears plane_amount and
   plane_viewer_depth and sets layers_fraction to 1. */
long __fastcall fog_state_choose_mode(s_fog_state *fog);

/* Clears the fogs that the flags switch off and limits the colors, amounts and distances of the others. */
void __fastcall fog_state_validate_layers(s_fog_state *fog);

/* Blends sheet settings by depth, fades the distance layers and mixes plane fog with the third
   layer. A whole-cluster fog gives full depth. Below a plane, a viewer whose cluster fails
   cluster_contains_fog gets zero. That test accepts any fog when there is no plane tag (NONE), and
   every cluster while its all-clusters override is set. */
void __fastcall fog_state_blend_by_plane_depth(
	point3f const *point, long cluster_index, s_fog_state *fog, bool fills_cluster);

#endif
