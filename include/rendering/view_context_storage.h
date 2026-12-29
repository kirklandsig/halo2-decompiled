/* The renderer keeps the current split-screen view, the camera's place in the level and the sky
   and fog visible from there in g_render_view_storage. */

#ifndef VIEW_CONTEXT_STORAGE_H
#define VIEW_CONTEXT_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "fog_state.h"

/* A failed camera lookup sets camera_lookup_failed. The view keeps its last cluster and leaf if both are still
   in range. Otherwise both become NONE. */
struct s_view_context_storage
{
	long view_index;  /* View number 0 to 3, or NONE for the interface over all views. */
	long local_user;  /* NONE without a local player */
	long controller_index;  /* NONE without a controller */
	long leaf;
	long cluster;
	bool camera_lookup_failed;
	byte sky_has_render_model;  /* true even when fog hides the sky */
	byte unknown16[2];
	long sky_index;  /* Index in the scenario's skies, or NONE. */

	/* render_world_view copies the whole s_fog_state here and saves it with the frame.
	   The rendering passes read individual fields. A byte array covers a run of fields that no pass reads from this
	   copy. s_fog_state (fog_state.h) names and explains every field. Amounts range from 0 to 1 and distances are in
	   world units. */
	union
	{
		byte frame_records[sizeof(s_fog_state)];
		struct
		{
			long fog_mode;  /* e_fog_mode */
			byte background_and_fog[offsetof(s_fog_state, first_layer_amount) -
				offsetof(s_fog_state, background_color)];
			real first_layer_amount;
			byte layer_ranges_and_colors[offsetof(s_fog_state, flat_amount) -
				offsetof(s_fog_state, first_layer_start)];
			real flat_amount;  /* Combined opacity of the third layer and plane fog over the view. */

			long sheets_tag_index;  /* Tag index or NONE */
			byte sheet_colors[offsetof(s_fog_state, minimum_sheet_amount) -
				offsetof(s_fog_state, sheet_color)];
			real minimum_sheet_amount;
			real maximum_sheet_amount;
			real sheet_start_distance;
			real sheet_end_distance;
			byte draws_sheets_early;
			byte unknownb5[3];

			long plane_tag_index;  /* Tag index or NONE */
			color3f plane_color;
			real plane_amount;
			real plane_full_distance;
			real plane_full_depth;  /* Depth at which the fog reaches full strength. */
			byte plane_fade_and_blend[offsetof(s_fog_state, gamma_weight) -
				offsetof(s_fog_state, fade_start_distance)];

			real gamma_weight;  /* How far the fog replaces the usual glow settings. */
			real brightness_threshold;  /* Pixels above this brightness glow. */
			real bloom_strength;
			real target_gamma;
			/* The viewer's cluster can suppress fog layers (fog_records.h) and hide water (0x10,
			   k_view_hides_water_flag in render_lights_shadows_sky.cpp). */
			dword flags;

			byte plane_and_presence[offsetof(s_fog_state, plane_distance) -
				offsetof(s_fog_state, plane)];
			real plane_distance;  /* Negative inside the fog. */
			real plane_viewer_depth;  /* Viewer depth from 0 to 1. Reset to zero if a layer takes over the fog. */
			real plane_start_distance;
			bool draws_layers_with_plane;
			byte unknown131[3];
			real layers_fraction;
			real first_layer_priority;
		};
	};
};

#include "render_view_storage.h"

CHECK_OFFSET(s_view_context_storage, view_index, 0x0);
CHECK_OFFSET(s_view_context_storage, local_user, 0x4);
CHECK_OFFSET(s_view_context_storage, controller_index, 0x8);
CHECK_OFFSET(s_view_context_storage, leaf, 0xc);
CHECK_OFFSET(s_view_context_storage, cluster, 0x10);
CHECK_OFFSET(s_view_context_storage, camera_lookup_failed, 0x14);
CHECK_OFFSET(s_view_context_storage, sky_has_render_model, 0x15);
CHECK_OFFSET(s_view_context_storage, sky_index, 0x18);
CHECK_OFFSET(s_view_context_storage, fog_mode, 0x1c);
CHECK_OFFSET(s_view_context_storage, background_and_fog, 0x20);
CHECK_OFFSET(s_view_context_storage, first_layer_amount, 0x44);
CHECK_OFFSET(s_view_context_storage, flat_amount, 0x84);
CHECK_OFFSET(s_view_context_storage, sheets_tag_index, 0x88);
CHECK_OFFSET(s_view_context_storage, minimum_sheet_amount, 0xa4);
CHECK_OFFSET(s_view_context_storage, maximum_sheet_amount, 0xa8);
CHECK_OFFSET(s_view_context_storage, sheet_start_distance, 0xac);
CHECK_OFFSET(s_view_context_storage, sheet_end_distance, 0xb0);
CHECK_OFFSET(s_view_context_storage, draws_sheets_early, 0xb4);
CHECK_OFFSET(s_view_context_storage, plane_tag_index, 0xb8);
CHECK_OFFSET(s_view_context_storage, plane_amount, 0xc8);
CHECK_OFFSET(s_view_context_storage, plane_full_depth, 0xd0);
CHECK_OFFSET(s_view_context_storage, gamma_weight, 0xfc);
CHECK_OFFSET(s_view_context_storage, brightness_threshold, 0x100);
CHECK_OFFSET(s_view_context_storage, bloom_strength, 0x104);
CHECK_OFFSET(s_view_context_storage, flags, 0x10c);
CHECK_OFFSET(s_view_context_storage, plane_distance, 0x124);
CHECK_OFFSET(s_view_context_storage, plane_viewer_depth, 0x128);
CHECK_OFFSET(s_view_context_storage, draws_layers_with_plane, 0x130);

CHECK_SIZE(s_view_context_storage, 0x13c);

#endif
