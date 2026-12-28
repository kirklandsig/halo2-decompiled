// @flags /O2 /arch:SSE /Gr
/* Combines nearby fog and plane fog, then chooses the background and far clip for the view.
   Plane fog fills the negative side of a plane or a whole cluster (a region of the level).
   The first two layers are the distance layers, which thicken with distance. The third has the same amount
   at every distance. Flat fog is the plane fog mixed with the third layer.
   The far clip sets the distance beyond which the renderer can omit hidden geometry.
   The one function here is fog_state_compute_for_view. fog_cluster_blending.cpp blends the nearby fog,
   fog_plane_lookup.cpp finds the plane fog and fog_state.cpp combines them. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <string.h>
#include "fog_view_state.h"
#include "fog_cluster_blending.h"
#include "fog_plane_lookup.h"
#include "fog_state.h"
#include "render_device.h"
#include "fog_records.h"
#include "tag_links.h"

/* Each view clears these three flags. The position is that of the last view whose fog was computed.
   Nothing reads any of them. */
bool g_unused_fog_view_flag_1;
bool g_unused_fog_view_flag_2;
bool g_unused_fog_view_flag_3;
point3f g_unused_fog_view_position;

// Limits one channel of the blended background color to the range from zero to one.
static __forceinline real fog_color_channel_pin(real channel)
{
	if (channel < 0.0f)
		channel = 0.0f;
	else if (channel > 1.0f)
		channel = 1.0f;
	return channel;
}

// Works out the fog of a view and writes it to output. Opaque flat fog hides the sky if present.
// Without sky or plane fog, an opaque distance layer sets the background and far clip. With first_layer_priority
// at zero, a translucent second layer over an opaque first mixes their colors and uses the farther end.
// @retail 0x12e5e0
void fog_state_compute_for_view(long cluster_index, s_fog_state *output, point3f const *position,
	vector3f const *view_direction, byte has_sky, bool enabled)
{
	// This second pointer to the record stands to match the original's code.
	s_fog_state *fog = output;
	memset(fog, 0, sizeof(*fog));
	fog->sheets_tag_index = NONE;
	fog->plane_tag_index = NONE;
	fog->is_sky_visible = has_sky;
	if (g_loaded_level_section && g_scenario && cluster_index != NONE && enabled)
	{
		// Blend nearby fog first so it can affect the color and strength of the plane fog.
		g_unused_fog_view_position = *position;
		fog_state_blend_clusters(cluster_index, position, view_direction, fog);
		bool fills_cluster = fog_state_find_plane(fog, cluster_index, position, view_direction);

		// The depth calculation uses the layer limits and can blend the sheet settings.
		fog_state_validate_layers(fog);
		fog_state_blend_by_plane_depth(position, cluster_index, fog, fills_cluster);
		fog_state_validate_sheets(fog);
		long mode = fog_state_choose_mode(fog);
		fog->fog_mode = mode;

		// Flat fog can cover the sky completely. Otherwise keep the sky behind it.
		// When it covers the sky, the third layer counts as opaque too. Shader inputs read its amount.
		if (has_sky)
		{
			if (fog->flat_amount < 1.0f)
			{
				fog->is_sky_visible = true;
				fog->covers_sky = fog->flat_amount > 0.0f;
			}
			else
			{
				fog->is_sky_visible = false;
				fog->background_color = fog->flat_color;
				fog->third_layer_amount = 1.0f;
			}
		}
		else if (fog->plane_amount == 0.0f)
		{
			// first_layer_priority is still zero from the initial clear. An opaque second layer
			// therefore wins even when both layers are opaque.
			if (fog->first_layer_amount == 1.0f && (fog->second_layer_amount == 0.0f || fog->first_layer_priority == 1.0f))
			{
				fog->background_color = fog->first_layer_color;
				fog->far_clip_distance = fog->first_layer_end;
				fog->has_far_clip = true;
			}
			else if (fog->second_layer_amount == 1.0f && (fog->first_layer_amount == 0.0f || fog->first_layer_priority == 0.0f))
			{
				fog->background_color = fog->second_layer_color;
				fog->far_clip_distance = fog->second_layer_end;
				fog->has_far_clip = true;
			}
			else if (fog->first_layer_amount == 1.0f || fog->second_layer_amount == 1.0f)
			{
				// Both layers show. Mix their visible shares and clip at the farther end.
				real first_amount = fog->first_layer_amount;
				real second_amount = fog->second_layer_amount;
				real second_cover = (1.0f - fog->first_layer_priority) * second_amount;
				real first_cover = fog->first_layer_priority * first_amount;
				real first_share = (1.0f - second_cover) * first_amount;
				real second_share = (1.0f - first_cover) * second_amount;
				color3f const &first = fog->first_layer_color;
				color3f const &second = fog->second_layer_color;
				fog->background_color.red = fog_color_channel_pin(first_share * first.red + second.red * second_share);
				fog->background_color.green = fog_color_channel_pin(first_share * first.green + second.green * second_share);
				fog->background_color.blue = fog_color_channel_pin(first_share * first.blue + second.blue * second_share);
				fog->far_clip_distance = fog->first_layer_end > fog->second_layer_end ?
					fog->first_layer_end : fog->second_layer_end;
				fog->has_far_clip = true;
			}
		}

		// Read the draw order from the tags selected for this view.
		if (mode == _fog_mode_plane && fog->plane_tag_index != NONE &&
			fog->plane_viewer_depth == 0.0f && fog->layers_fraction == 0.0f)
		{
			if ((bool)((s_fog_tag_flags *)g_tag_instances[fog->plane_tag_index & k_tag_index_mask].bytes)->draws_layers_with_plane)
				fog->draws_layers_with_plane = true;
		}
		if (fog->sheets_tag_index != NONE)
			fog->draws_sheets_early =
				(bool)((s_fog_tag_flags *)g_tag_instances[fog->sheets_tag_index & k_tag_index_mask].bytes)->draws_sheets_early;
		g_fog_gamma_weight = fog->gamma_weight;
		g_fog_gamma = fog->target_gamma;
	}
	g_unused_fog_view_flag_1 = false;
	g_unused_fog_view_flag_2 = false;
	g_unused_fog_view_flag_3 = false;
}
