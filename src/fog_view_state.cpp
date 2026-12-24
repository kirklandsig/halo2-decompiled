// @flags /O2 /arch:SSE /Gr
/* Works out the whole fog of a view: calls the steps in their order and then decides what stands behind the
   fog and how far one can see. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <string.h>

struct s_fog_state;
struct s_fog_plane_view;
struct s_fog_cluster_blend_result;
void fog_state_blend_clusters(long view_cluster_index, point3f const *view_position, vector3f const *view_direction, s_fog_cluster_blend_result *result);
bool fog_state_find_plane(s_fog_state *state, long cluster_index, point3f const *point, vector3f const *normal);
void fog_state_validate_layers(s_fog_state *fog);
void fog_state_blend_by_plane_depth(point3f const *point, long cluster_index, s_fog_plane_view *fog, bool force);
void fog_state_validate_sheets(s_fog_state *fog);
long fog_state_choose_mode(s_fog_state *fog);

/* The fog of a view, which the renderer copies into g_frame_storage. The amounts go from 0 to 1. flat_color
   is the color of the plane fog and the third layer together. covers_sky means that the fog is also drawn
   over the sky. plane_viewer_depth is how deep the viewer is in the plane fog, from 0 to 1, and
   layers_fraction the share that the first two layers keep beside it. */
struct s_view_fog_state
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
	real first_layer_amount;
	real field_2c;
	real first_layer_end;
	color3f second_layer_color;
	real second_layer_amount;
	real field_44;
	real second_layer_end;
	byte field_4c[0xc];
	real third_layer_amount;
	color3f flat_color;
	real flat_amount;
	long sheets_tag_index;
	byte field_70[0x28];
	bool field_98;
	byte field_99[3];
	long plane_tag_index;
	byte field_a0[0xc];
	real plane_amount;
	byte field_b0[0x30];
	real gamma_weight;
	byte field_e4[8];
	real target_gamma;
	byte field_f0[0x1c];
	real plane_viewer_depth;
	byte field_110[4];
	bool draws_layers_with_plane;
	byte field_115[3];
	real layers_fraction;
	real first_layer_priority;
};

/* the first byte of the tag of a plane fog (which uses the first flag) or of fog sheets (the second) */
struct s_fog_tag_flags
{
	byte draws_layers_with_plane : 1;
	byte draws_sheets_early : 1;
	byte field_2 : 6;
};

/* cleared for each view; nothing reads them */
bool g_4e64b8;
bool g_4e64b9;
bool g_4e64ba;
point3f g_fog_view_position;
extern real g_fog_gamma_weight;
extern real g_fog_gamma;

static __forceinline real fog_color_channel_pin(real channel)
{
	if (channel < 0.0f) channel = 0.0f;
	else if (channel > 1.0f) channel = 1.0f;
	return channel;
}

// Works out the fog of a view from its cluster, position and direction, and writes it to output, which holds
// an s_view_fog_state. has_sky tells whether a sky can be seen from the cluster; it is not drawn if the flat
// fog hides it all. Without a sky and plane fog, a layer that gets fully dense hides all that is behind it:
// its color becomes the background, and the view need not reach beyond its end. No step sets
// first_layer_priority, so it is 0 here.
// @retail 0x12e5e0
void fog_state_compute_for_view(long cluster_index, byte *output, point3f const *position, vector3f const *view_direction, byte has_sky, bool enabled)
{
	s_view_fog_state *fog = (s_view_fog_state *)output;
	memset(fog, 0, sizeof(*fog));
	fog->sheets_tag_index = NONE;
	fog->plane_tag_index = NONE;
	fog->is_sky_visible = has_sky;
	if (g_loaded_level_section && g_scenario && cluster_index != NONE && enabled)
	{
		g_fog_view_position = *position;
		fog_state_blend_clusters(cluster_index, position, view_direction, (s_fog_cluster_blend_result *)fog);
		bool fills_cluster = fog_state_find_plane((s_fog_state *)fog, cluster_index, position, view_direction);
		fog_state_validate_layers((s_fog_state *)fog);
		fog_state_blend_by_plane_depth(position, cluster_index, (s_fog_plane_view *)fog, fills_cluster);
		fog_state_validate_sheets((s_fog_state *)fog);
		long mode = fog_state_choose_mode((s_fog_state *)fog);
		fog->fog_mode = mode;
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
				fog->far_clip_distance = fog->first_layer_end > fog->second_layer_end ? fog->first_layer_end : fog->second_layer_end;
				fog->has_far_clip = true;
			}
		}
		if (mode == 3 && fog->plane_tag_index != NONE && fog->plane_viewer_depth == 0.0f && fog->layers_fraction == 0.0f)
		{
			if ((bool)((s_fog_tag_flags *)g_tag_instances[fog->plane_tag_index & 0xffff].bytes)->draws_layers_with_plane)
				fog->draws_layers_with_plane = true;
		}
		if (fog->sheets_tag_index != NONE)
			fog->field_98 = (bool)((s_fog_tag_flags *)g_tag_instances[fog->sheets_tag_index & 0xffff].bytes)->draws_sheets_early;
		g_fog_gamma_weight = fog->gamma_weight;
		g_fog_gamma = fog->target_gamma;
	}
	g_4e64b8 = false;
	g_4e64b9 = false;
	g_4e64ba = false;
}
