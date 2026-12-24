#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_default_placement.h"
#include "game_engine_events.h"
#include <math.h>
// @flags /O2 /Ob1 /arch:SSE /Gr

struct s_cutscene_flag_pose
{
	byte field_0[0x24];
	point3f position;
	real yaw;
	real pitch;
};

struct s_hs_teleport_scenario
{
	byte field_0[0x1e4];
	s_cutscene_flag_pose *cutscene_flags;
};

struct s_object_flag_placement_view
{
	byte field_0[0x14];
	long parent_index;
	signed char parent_node_index;
	byte field_19[0x116 - 0x19];
	short node_matrices_offset;
	byte field_118[0x13c - 0x118];
	long player_index;
	byte field_140[0x150 - 0x140];
	vector3f facing_goal;
	vector3f aim_goal;
	byte field_168[0x180 - 0x168];
	vector3f look_goal;
};

void object_reset_after_teleport(long arg_0);
void object_placement_restore_hidden(long arg_0);
struct s_object;
s_object *object_try_get(long arg_0, dword arg_1);
vector3f *vector3f_get_up_for_forward(vector3f const *arg_0, vector3f *arg_1);
void matrix4x3_invert(transform4x3f const *arg_0, transform4x3f *arg_1);
bool player_teleport_biped(long arg_0, long arg_2, point3f const *arg_1);
void player_control_point_view(long arg_0, vector3f const *arg_1);

PRIVATE __forceinline real vector3d_dot_product_components(real arg_0, real arg_1, real arg_2, real arg_3, real arg_4, real arg_5)
{
	real local_0 = arg_0 * arg_1;
	local_0 += arg_2 * arg_3;
	local_0 += arg_4 * arg_5;
	return local_0;
}

// Applies a cutscene flag position or facing to an object and updates the local player view as needed.
// @retail 0x29ffb0
void __stdcall hs_object_apply_cutscene_flag(long arg_0, short arg_1, bool arg_2, bool arg_3)
{
	if (arg_0 != NONE)
	{
		s_object_flag_placement_view *local_0 = (s_object_flag_placement_view *)object_get(arg_0);
		s_cutscene_flag_pose *local_1 = &((s_hs_teleport_scenario *)g_scenario)->cutscene_flags[arg_1];
		if (arg_2)
		{
			if (local_0->parent_index != NONE)
				object_detach_by_type(arg_0);
			else
			{
				s_object_default_placement_view *local_2 = (s_object_default_placement_view *)local_0;
				if (TEST_FIELD_BIT(local_2->hidden))
				{
					s_object_default_placement_view *placed = object_default_placement_get(arg_0);
					placed->hidden = false;
					if (!TEST_FIELD_BIT(placed->is_in_clusters) && g_object_globals && *(byte *)g_object_globals)
						object_add_to_clusters(arg_0, 0);
				}
			}
		}
		vector3f local_3;
		vector3f local_4;
		vector3f local_5;
		real local_6 = (real)cos(local_1->pitch);
		local_3.i = (real)cos(local_1->yaw) * local_6;
		local_3.j = (real)sin(local_1->yaw) * local_6;
		local_3.k = (real)sin(local_1->pitch);
		vector3f_get_up_for_forward(&local_3, &local_4);
		object_reset_after_teleport(arg_0);
		object_placement_restore_hidden(arg_0);
		s_object_flag_placement_view *local_7 = (s_object_flag_placement_view *)object_try_get(arg_0, 3);
		if (local_7)
		{
			long local_8 = NONE;
			s_object_flag_placement_view *local_9 = (s_object_flag_placement_view *)object_try_get(arg_0, 3);
			if (local_9)
				local_8 = local_9->player_index;
			if (local_7->parent_index != NONE)
			{
				s_object_flag_placement_view *local_10 = (s_object_flag_placement_view *)object_get(local_7->parent_index);
				transform4x3f local_11;
				matrix4x3_invert((transform4x3f *)((byte *)local_10 + local_10->node_matrices_offset) + local_7->parent_node_index, &local_11);
				local_5.i = vector3d_dot_product_components(local_11.left.i, local_3.j, local_11.up.i, local_3.k, local_11.forward.i, local_3.i);
				local_5.j = vector3d_dot_product_components(local_11.left.j, local_3.j, local_11.up.j, local_3.k, local_11.forward.j, local_3.i);
				local_5.k = vector3d_dot_product_components(local_11.left.k, local_3.j, local_11.up.k, local_3.k, local_11.forward.k, local_3.i);
			}
			else
				local_5 = local_3;
			if (arg_3)
			{
				local_7->facing_goal = local_3;
				local_7->aim_goal = local_3;
				local_7->look_goal = local_3;
			}
			if (local_8 != NONE)
			{
				if (arg_2)
				{
					player_teleport_biped(local_8, NONE, &local_1->position);
					arg_2 = false;
				}
				if (arg_3)
				{
					s_event_player *local_12 = event_player_get(local_8);
					if (local_12->local_index != NONE)
						player_control_point_view(local_12->local_index, &local_5);
				}
			}
		}
		object_set_position_and_axes(arg_0, arg_2 ? &local_1->position : NULL, arg_3 ? &local_3 : NULL, arg_3 ? &local_4 : NULL, NULL, false);
	}
}
