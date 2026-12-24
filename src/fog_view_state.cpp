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
	long field_0;
	color3f field_4;
	byte field_10;
	bool field_11;
	byte field_12[2];
	real field_14;
	bool field_18;
	byte field_19[3];
	color3f field_1c;
	real field_28;
	real field_2c;
	real field_30;
	color3f field_34;
	real field_40;
	real field_44;
	real field_48;
	byte field_4c[0xc];
	real field_58;
	color3f field_5c;
	real field_68;
	long field_6c;
	byte field_70[0x28];
	bool field_98;
	byte field_99[3];
	long field_9c;
	byte field_a0[0xc];
	real field_ac;
	byte field_b0[0x30];
	real field_e0;
	byte field_e4[8];
	real field_ec;
	byte field_f0[0x1c];
	real field_10c;
	byte field_110[4];
	bool field_114;
	byte field_115[3];
	real field_118;
	real field_11c;
};

struct s_fog_tag_flags
{
	byte field_0 : 1;
	byte field_1 : 1;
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
	arg_0->field_6c = NONE;
	arg_0->field_9c = NONE;
	arg_0->field_10 = arg_4;
	if (g_loaded_level_section && g_scenario && arg_1 != NONE && arg_5)
	{
		g_fog_view_position = *arg_2;
		fog_state_blend_clusters(arg_1, arg_2, arg_3, (s_fog_cluster_blend_result *)arg_0);
		bool local_0 = fog_state_find_plane((s_fog_state *)arg_0, arg_1, arg_2, arg_3);
		fog_state_validate_layers((s_fog_state *)arg_0);
		fog_state_blend_by_plane_depth(arg_2, arg_1, (s_fog_plane_view *)arg_0, local_0);
		fog_state_validate_sheets((s_fog_state *)arg_0);
		long local_1 = fog_state_choose_mode((s_fog_state *)arg_0);
		arg_0->field_0 = local_1;
		if (arg_4)
		{
			if (arg_0->field_68 < 1.0f)
			{
				arg_0->field_10 = true;
				arg_0->field_11 = arg_0->field_68 > 0.0f;
			}
			else
			{
				arg_0->field_10 = false;
				arg_0->field_4 = arg_0->field_5c;
				arg_0->field_58 = 1.0f;
			}
		}
		else if (arg_0->field_ac == 0.0f)
		{
			if (arg_0->field_28 == 1.0f && (arg_0->field_40 == 0.0f || arg_0->field_11c == 1.0f))
			{
				arg_0->field_4 = arg_0->field_1c;
				arg_0->field_14 = arg_0->field_30;
				arg_0->field_18 = true;
			}
			else if (arg_0->field_40 == 1.0f && (arg_0->field_28 == 0.0f || arg_0->field_11c == 0.0f))
			{
				arg_0->field_4 = arg_0->field_34;
				arg_0->field_14 = arg_0->field_48;
				arg_0->field_18 = true;
			}
			else if (arg_0->field_28 == 1.0f || arg_0->field_40 == 1.0f)
			{
				real local_3 = arg_0->field_28;
				real local_2 = arg_0->field_40;
				real local_7 = (1.0f - arg_0->field_11c) * local_2;
				real local_6 = arg_0->field_11c * local_3;
				real local_4 = (1.0f - local_7) * local_3;
				real local_5 = (1.0f - local_6) * local_2;
				color3f const &first = arg_0->field_1c;
				color3f const &second = arg_0->field_34;
				arg_0->field_4.red = fog_color_channel_pin(local_4 * first.red + second.red * local_5);
				arg_0->field_4.green = fog_color_channel_pin(local_4 * first.green + second.green * local_5);
				arg_0->field_4.blue = fog_color_channel_pin(local_4 * first.blue + second.blue * local_5);
				arg_0->field_14 = arg_0->field_30 > arg_0->field_48 ? arg_0->field_30 : arg_0->field_48;
				arg_0->field_18 = true;
			}
		}
		if (local_1 == 3 && arg_0->field_9c != NONE && arg_0->field_10c == 0.0f && arg_0->field_118 == 0.0f)
		{
			if ((bool)((s_fog_tag_flags *)g_tag_instances[arg_0->field_9c & 0xffff].bytes)->field_0)
				arg_0->field_114 = true;
		}
		if (arg_0->field_6c != NONE)
			arg_0->field_98 = (bool)((s_fog_tag_flags *)g_tag_instances[arg_0->field_6c & 0xffff].bytes)->field_1;
		g_fog_gamma_weight = arg_0->field_e0;
		g_fog_gamma = arg_0->field_ec;
	}
	g_4e64b8 = false;
	g_4e64b9 = false;
	g_4e64ba = false;
}
