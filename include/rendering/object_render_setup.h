/* The records that carry an object from the choice of its models to the visible geometry list.
   s_object_render_batch holds the models to draw together and their overlays. s_object_render_request adds
   the object's bounds, opacity and depth group. Start at object_render_batch_setup, which chooses the detail
   level and the shield, camouflage and function overlays for the current view. */

#ifndef OBJECT_RENDER_SETUP_H
#define OBJECT_RENDER_SETUP_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "object_drawing_state.h"

/* The two bounds flags control how much of the picture behind the object camouflage can sample. */
enum
{
	_render_batch_camouflage_bit = 1,
	_render_batch_unbounded_bit = 3,
	_render_batch_empty_bounds_bit = 4,

	k_render_batch_shield_hit_flag = 1,
	k_render_batch_camouflage_flag = 1 << _render_batch_camouflage_bit,
	k_render_batch_always_camouflaged_flag = 4,  /* by the model */
	k_render_batch_unbounded_flag = 1 << _render_batch_unbounded_bit,
	k_render_batch_empty_bounds_flag = 1 << _render_batch_empty_bounds_bit,
	k_render_batch_overcharge_flag = 0x20,
	k_render_batch_light_transfer_flag = 0x40,  /* the vertex lighting data of the model is loaded */
	k_render_batch_function_overlay_flag = 0x80,
};

enum { k_render_batch_model_limit = 5 };

/* Each overlay in a batch has a material and strength. Camouflage replaces the usual model draw. */
struct s_object_render_overlays
{
	long shield_hit_material;
	long camouflage_material;
	long overcharge_material;
	long function_material;
	real shield_hit_strength; /* Current shield vitality. */
	real camouflage_strength;
	real overcharge_strength; /* One minus shield vitality, negative while overcharged. */
	real function_strength; /* Positive value of the function named by the model. */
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

/* The renderer batches the object's own model or the first-person arms, weapons and visible body.
   A model has the same index in every array. */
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

/* The visibility pass builds one request per object. Overlays and attached objects get modified copies. */
struct s_object_render_request
{
	long object_index;
	s_object_render_batch batch;
	point3f bounds_center;
	real bounds_radius;
	// Child and overlay requests copy this zero. Submission ignores it.
	long cleared_on_setup; /* Cleared when the visibility pass builds the request. */
	bool is_in_sky;
	byte unknown1a9[3];
	/* Both fields hold _visible_entry_*_bit flags (visible_geometry_entries.h).
	   Function and camouflage overlays move the part flags into geometry_flags.
	   Shield overlays keep both sets of flags. Submission combines them. */
	dword geometry_flags;
	dword part_visibility_flags;
	real projected_diameter;  /* in pixels */
	real camera_distance; /* World distance multiplied by the camera scale. */
	byte distance_opacity; /* 0 skips submission, 255 is fully opaque. */
	byte unknown1bd;
	short cluster_mask_index; /* NONE skips the per-part cluster test. */
	/* A depth group sorts an object's transparent overlay or camouflage surfaces together.
	   Overlays allocate a group index from depth_group_counter. */
	long depth_group_index;
	long depth_group_type;  /* e_depth_group_type (visible_geometry_list.h). Without a group the console can
	                           leave this unset. The port initializes it to NONE. */
	long *depth_group_counter;
	bool has_depth_group;
	byte unknown1cd[3];
	long override_material_index; /* NONE uses the model materials. */
	bool is_camouflage_pass;
	byte unknown1d5[3];
	real camouflage_strength;
	real overlay_opacity; /* Shield or function strength, negative for an overcharged shield. */
	real group_depth; /* Distance from the query center to the bounds center along the camera's forward axis. */
};
CHECK_SIZE(s_object_render_request, 0x1e4);
CHECK_OFFSET(s_object_render_request, batch, 0x4);
CHECK_OFFSET(s_object_render_request, bounds_center, 0x194);
CHECK_OFFSET(s_object_render_request, geometry_flags, 0x1ac);
CHECK_OFFSET(s_object_render_request, distance_opacity, 0x1bc);

/* Sets the flags, overlays and sort levels of a render batch and returns the number of models to draw,
   zero for a hidden object, hidden parent or missing model. batch_storage points to an
   s_object_render_batch. Supply both output pointers. ignores_first_person forces first-person use off.
   With models to draw, detail_level gets 4 for first-person models, 5 for objects that never fade,
   otherwise a level from 0 (least detail, far away) upward based on the scaled camera distance. That level
   stops at 4 if the vertex lighting data is loaded, or else at g_render_object_detail_level_limit (4 for one
   view, 3 for two or three, 2 for four). The port can select a split-screen limit for one view in
   render_set_split_screen_detail. With no models, detail_level is untouched.
   query_mode selects the camera (0), a light (1) or a shadow (2). See e_visibility_query_mode.
   Light and shadow queries skip vertex lighting and all overlays except camouflage. */
short __fastcall object_render_batch_setup(
	byte *batch_storage, long object_index, real distance, long query_mode,
	bool *uses_first_person_models, bool ignores_first_person, signed char *detail_level);

#endif
