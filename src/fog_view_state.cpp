// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <string.h>

struct s_fog_state;
struct s_fog_plane_view;
struct s_fog_cluster_blend_result;
void fog_state_blend_clusters(long arg_0, point3f const *arg_1, vector3f const *arg_2, s_fog_cluster_blend_result *arg_3);
bool fog_state_find_plane(s_fog_state *state, long cluster_index, point3f const *point, vector3f const *normal);
void fog_state_validate_layers(s_fog_state *fog);
void fog_state_blend_by_plane_depth(point3f const *point, long cluster_index, s_fog_plane_view *fog, bool force);
void fog_state_validate_sheets(s_fog_state *fog);
long fog_state_choose_mode(s_fog_state *fog);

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

struct s_fog_tag_flags
{
	byte draws_layers_with_plane : 1;
	byte draws_sheets_early : 1;
	byte field_2 : 6;
};

bool g_4e64b8;
bool g_4e64b9;
bool g_4e64ba;
point3f g_fog_view_position;
extern real g_fog_gamma_weight;
extern real g_fog_gamma;

static __forceinline real fog_color_channel_pin(real arg_0)
{
	if (arg_0 < 0.0f) arg_0 = 0.0f;
	else if (arg_0 > 1.0f) arg_0 = 1.0f;
	return arg_0;
}

// Works out the fog of a view from its cluster, position and direction, with its background color.
// @retail 0x12e5e0
void fog_state_compute_for_view(long arg_1, byte *arg_6, point3f const *arg_2, vector3f const *arg_3, byte arg_4, bool arg_5)
{
	s_view_fog_state *arg_0 = (s_view_fog_state *)arg_6;
	memset(arg_0, 0, sizeof(*arg_0));
	arg_0->sheets_tag_index = NONE;
	arg_0->plane_tag_index = NONE;
	arg_0->is_sky_visible = arg_4;
	if (g_loaded_level_section && g_scenario && arg_1 != NONE && arg_5)
	{
		g_fog_view_position = *arg_2;
		fog_state_blend_clusters(arg_1, arg_2, arg_3, (s_fog_cluster_blend_result *)arg_0);
		bool local_0 = fog_state_find_plane((s_fog_state *)arg_0, arg_1, arg_2, arg_3);
		fog_state_validate_layers((s_fog_state *)arg_0);
		fog_state_blend_by_plane_depth(arg_2, arg_1, (s_fog_plane_view *)arg_0, local_0);
		fog_state_validate_sheets((s_fog_state *)arg_0);
		long local_1 = fog_state_choose_mode((s_fog_state *)arg_0);
		arg_0->fog_mode = local_1;
		if (arg_4)
		{
			if (arg_0->flat_amount < 1.0f)
			{
				arg_0->is_sky_visible = true;
				arg_0->covers_sky = arg_0->flat_amount > 0.0f;
			}
			else
			{
				arg_0->is_sky_visible = false;
				arg_0->background_color = arg_0->flat_color;
				arg_0->third_layer_amount = 1.0f;
			}
		}
		else if (arg_0->plane_amount == 0.0f)
		{
			if (arg_0->first_layer_amount == 1.0f && (arg_0->second_layer_amount == 0.0f || arg_0->first_layer_priority == 1.0f))
			{
				arg_0->background_color = arg_0->first_layer_color;
				arg_0->far_clip_distance = arg_0->first_layer_end;
				arg_0->has_far_clip = true;
			}
			else if (arg_0->second_layer_amount == 1.0f && (arg_0->first_layer_amount == 0.0f || arg_0->first_layer_priority == 0.0f))
			{
				arg_0->background_color = arg_0->second_layer_color;
				arg_0->far_clip_distance = arg_0->second_layer_end;
				arg_0->has_far_clip = true;
			}
			else if (arg_0->first_layer_amount == 1.0f || arg_0->second_layer_amount == 1.0f)
			{
				real local_3 = arg_0->first_layer_amount;
				real local_2 = arg_0->second_layer_amount;
				real local_7 = (1.0f - arg_0->first_layer_priority) * local_2;
				real local_6 = arg_0->first_layer_priority * local_3;
				real local_4 = (1.0f - local_7) * local_3;
				real local_5 = (1.0f - local_6) * local_2;
				color3f const &first = arg_0->first_layer_color;
				color3f const &second = arg_0->second_layer_color;
				arg_0->background_color.red = fog_color_channel_pin(local_4 * first.red + second.red * local_5);
				arg_0->background_color.green = fog_color_channel_pin(local_4 * first.green + second.green * local_5);
				arg_0->background_color.blue = fog_color_channel_pin(local_4 * first.blue + second.blue * local_5);
				arg_0->far_clip_distance = arg_0->first_layer_end > arg_0->second_layer_end ? arg_0->first_layer_end : arg_0->second_layer_end;
				arg_0->has_far_clip = true;
			}
		}
		if (local_1 == 3 && arg_0->plane_tag_index != NONE && arg_0->plane_viewer_depth == 0.0f && arg_0->layers_fraction == 0.0f)
		{
			if ((bool)((s_fog_tag_flags *)g_tag_instances[arg_0->plane_tag_index & 0xffff].bytes)->draws_layers_with_plane)
				arg_0->draws_layers_with_plane = true;
		}
		if (arg_0->sheets_tag_index != NONE)
			arg_0->field_98 = (bool)((s_fog_tag_flags *)g_tag_instances[arg_0->sheets_tag_index & 0xffff].bytes)->draws_sheets_early;
		g_fog_gamma_weight = arg_0->gamma_weight;
		g_fog_gamma = arg_0->target_gamma;
	}
	g_4e64b8 = false;
	g_4e64b9 = false;
	g_4e64ba = false;
}
