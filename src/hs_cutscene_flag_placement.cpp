// @flags /O2 /Ob1 /arch:SSE /Gr
// Scripts use a scenario cutscene flag to move an object or turn it in place.
// For a local player, the flag also sets the direction of the view.

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_default_placement.h"
#include "game_engine_events.h"
#include <math.h>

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

void object_reset_after_teleport(long object_index);
void object_placement_restore_hidden(long object_index);
struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
vector3f *vector3f_get_up_for_forward(vector3f const *forward, vector3f *up);
void matrix4x3_invert(transform4x3f const *matrix, transform4x3f *inverse);
bool player_teleport_biped(long player_index, long target_index, point3f const *position);
void player_control_point_view(long player_index, vector3f const *forward);

// Each row of the inverse transform gives one component of the view direction.
// The products follow the original's order of evaluation.
PRIVATE __forceinline real vector3d_dot_product_components(real left, real y, real up, real z, real forward, real x)
{
	real sum = left * y;
	sum += up * z;
	sum += forward * x;
	return sum;
}

// Moving an attached object detaches it first. Even a change of facing alone resets the object's
// velocities and refreshes its physics.
// @retail 0x29ffb0
void __stdcall hs_object_apply_cutscene_flag(long object_index, short flag_index, bool move, bool turn)
{
	if (object_index != NONE)
	{
		s_object_flag_placement_view *object = (s_object_flag_placement_view *)object_get(object_index);
		s_cutscene_flag_pose *flag = &((s_hs_teleport_scenario *)g_scenario)->cutscene_flags[flag_index];
		if (move)
		{
			if (object->parent_index != NONE)
				object_detach_by_type(object_index);
			else
			{
				s_object_default_placement_view *placement = (s_object_default_placement_view *)object;
				if (TEST_FIELD_BIT(placement->hidden))
				{
					s_object_default_placement_view *placed = object_default_placement_get(object_index);
					placed->hidden = false;
					if (!TEST_FIELD_BIT(placed->is_in_clusters) && g_object_globals && *(byte *)g_object_globals)
						object_add_to_clusters(object_index, 0);
				}
			}
		}
		vector3f flag_forward;
		vector3f flag_up;
		vector3f view_forward;
		real cos_pitch = (real)cos(flag->pitch);
		flag_forward.i = (real)cos(flag->yaw) * cos_pitch;
		flag_forward.j = (real)sin(flag->yaw) * cos_pitch;
		flag_forward.k = (real)sin(flag->pitch);
		vector3f_get_up_for_forward(&flag_forward, &flag_up);
		object_reset_after_teleport(object_index);
		object_placement_restore_hidden(object_index);
		s_object_flag_placement_view *view_unit = (s_object_flag_placement_view *)object_try_get(object_index, 3);
		if (view_unit)
		{
			long controlling_player = NONE;
			// The repeated unit lookup matches the original's code.
			s_object_flag_placement_view *unit = (s_object_flag_placement_view *)object_try_get(object_index, 3);
			if (unit)
				controlling_player = unit->player_index;
			if (view_unit->parent_index != NONE)
			{
				// The view uses the parent node's axes. The unit's goals stay in world space.
				s_object_flag_placement_view *parent = (s_object_flag_placement_view *)object_get(view_unit->parent_index);
				transform4x3f node_inverse;
				matrix4x3_invert((transform4x3f *)((byte *)parent + parent->node_matrices_offset) + view_unit->parent_node_index, &node_inverse);
				view_forward.i = vector3d_dot_product_components(node_inverse.left.i, flag_forward.j, node_inverse.up.i, flag_forward.k, node_inverse.forward.i, flag_forward.i);
				view_forward.j = vector3d_dot_product_components(node_inverse.left.j, flag_forward.j, node_inverse.up.j, flag_forward.k, node_inverse.forward.j, flag_forward.i);
				view_forward.k = vector3d_dot_product_components(node_inverse.left.k, flag_forward.j, node_inverse.up.k, flag_forward.k, node_inverse.forward.k, flag_forward.i);
			}
			else
				view_forward = flag_forward;
			if (turn)
			{
				view_unit->facing_goal = flag_forward;
				view_unit->aim_goal = flag_forward;
				view_unit->look_goal = flag_forward;
			}
			if (controlling_player != NONE)
			{
				if (move)
				{
					// Even if the biped teleport fails, the final object update skips the position.
					player_teleport_biped(controlling_player, NONE, &flag->position);
					move = false;
				}
				if (turn)
				{
					s_event_player *player = event_player_get(controlling_player);
					if (player->local_index != NONE)
						player_control_point_view(player->local_index, &view_forward);
				}
			}
		}
		object_set_position_and_axes(object_index, move ? &flag->position : NULL, turn ? &flag_forward : NULL, turn ? &flag_up : NULL, NULL, false);
	}
}
