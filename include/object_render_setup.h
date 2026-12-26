/* Decides how an object is drawn in the current view: its detail level, and the overlay effects for
   shields, camouflage and object functions. */

#ifndef OBJECT_RENDER_SETUP_H
#define OBJECT_RENDER_SETUP_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "object_drawing_state.h"

/* Special materials that are drawn over the model of an object, or for camouflage in its place. For each the
   render model batch has a flag. */
struct s_object_render_overlays
{
	long shield_hit_material;
	long camouflage_material;
	long overcharge_material;
	long function_material;
	real shield_hit_strength;
	real camouflage_strength;
	real overcharge_strength;
	real function_strength;
};
CHECK_SIZE(s_object_render_overlays, 0x20);
CHECK_OFFSET(s_object_render_overlays, shield_hit_material, 0x0);
CHECK_OFFSET(s_object_render_overlays, camouflage_material, 0x4);
CHECK_OFFSET(s_object_render_overlays, overcharge_material, 0x8);
CHECK_OFFSET(s_object_render_overlays, function_material, 0xc);
CHECK_OFFSET(s_object_render_overlays, shield_hit_strength, 0x10);
CHECK_OFFSET(s_object_render_overlays, camouflage_strength, 0x14);
CHECK_OFFSET(s_object_render_overlays, overcharge_strength, 0x18);
CHECK_OFFSET(s_object_render_overlays, function_strength, 0x1c);

/* The flags of a batch. The two on bounds are for the space on the screen that the camouflage takes from the
   picture behind it. */
enum
{
	k_render_batch_shield_hit_flag = 1,
	k_render_batch_camouflage_flag = 2,
	k_render_batch_always_camouflaged_flag = 4,  /* by the model */
	k_render_batch_unbounded_flag = 8,
	k_render_batch_empty_bounds_flag = 0x10,
	k_render_batch_overcharge_flag = 0x20,
	k_render_batch_light_transfer_flag = 0x40,  /* the vertex lighting data of the model is loaded */
	k_render_batch_function_overlay_flag = 0x80,

	_render_batch_camouflage_bit = 1,
	_render_batch_unbounded_bit = 3,
	_render_batch_empty_bounds_bit = 4,
};

/* The models to draw for one object: its own, or in first person those of the weapons and arms. A model takes
   one place in every array. */
enum { k_render_batch_model_limit = 5 };

struct s_object_render_batch
{
	long matrix_sets[k_render_batch_model_limit];  /* handles of the render memory, or NONE */
	long region_counts[k_render_batch_model_limit];
	byte matrix_counts[k_render_batch_model_limit];
	byte unknown2d[3];
	long object_indices[k_render_batch_model_limit];
	s_shader_input_context *shader_inputs[k_render_batch_model_limit];
	long render_model_indices[k_render_batch_model_limit];
	byte is_first_person_foreground[k_render_batch_model_limit];
	signed char sections[k_render_batch_model_limit][k_model_region_limit];  /* NONE for nothing to draw */
	byte unknownc1;
	word sort_levels[k_render_batch_model_limit][k_model_region_limit];  /* of the transparent parts */
	short model_count;
	short detail_level;
	short scenery_lightmap_index;  /* the baked lighting of a scenery object, or NONE */
	bool uses_first_person_models;
	byte unknown169[3];
	dword flags;
	s_object_render_overlays overlays;
};

CHECK_LAYOUT(offsetof(s_object_render_batch, sections) == 0x71 &&
	offsetof(s_object_render_batch, sort_levels) == 0xc2 &&
	offsetof(s_object_render_batch, model_count) == 0x162 &&
	offsetof(s_object_render_batch, uses_first_person_models) == 0x168 &&
	offsetof(s_object_render_batch, flags) == 0x16c);
CHECK_OFFSET(s_object_render_batch, overlays, 0x170);
CHECK_SIZE(s_object_render_batch, 0x190);

/* All that visible_geometry_add needs of an object. An overlay or an attached object gets a changed copy. */
struct s_object_render_request
{
	long object_index;
	s_object_render_batch batch;
	point3f bounds_center;
	real bounds_radius;
	long unknown1a4;
	bool is_in_sky;
	byte unknown1a9[3];
	/* Render flags of the visible entries (index_cache_storage.h). An overlay is drawn without the second ones. */
	dword geometry_flags;
	dword part_visibility_flags;
	real projected_diameter;  /* in pixels */
	real camera_distance;
	byte distance_opacity;
	byte unknown1bd;
	short cluster_mask_index;
	long depth_group_index;
	long depth_group_type;
	long *depth_group_counter;
	bool has_depth_group;
	byte unknown1cd[3];
	long override_material_index;
	bool is_camouflage_pass;
	byte unknown1d5[3];
	real camouflage_strength;
	real overlay_opacity;
	real group_depth;
};
CHECK_SIZE(s_object_render_request, 0x1e4);
CHECK_OFFSET(s_object_render_request, batch, 0x4);
CHECK_OFFSET(s_object_render_request, bounds_center, 0x194);
CHECK_OFFSET(s_object_render_request, geometry_flags, 0x1ac);
CHECK_OFFSET(s_object_render_request, distance_opacity, 0x1bc);

// A query skips vertex lighting and all overlays except camouflage. Hidden objects return zero.
short __fastcall object_render_batch_setup(
	byte *output, long object_index, real distance, long query_mode, bool *uses_first_person_models, bool ignores_first_person,
	signed char *detail_level);

#endif
