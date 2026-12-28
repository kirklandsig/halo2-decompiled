// @flags /O2 /Ob1 /arch:SSE /Gr
// Scripts move an object or turn it in place using a cutscene flag, a position and facing on the map.
// For a local player, the flag also sets the direction of the view.

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_placement_flags.h"
#include "object_base_type.h"
#include "unit_record.h"
#include "player_datum.h"
#include <math.h>
#include "object_attachment.h"
#include "scenario_object_placement.h"
#include "object_queries.h"
#include "vector_angle_and_perpendicular.h"
#include "matrix4x3.h"
#include "player_relocation.h"
#include "player_control_view.h"
#include "cutscene_points.h"

// Returns one component of a direction after rotation by a transform.
// left, up and forward are the same component (i, j or k) of the transform's three axes.
// Three calls with the inverse of the parent node's transform give the view direction in the node's axes.
// The products follow the original's order of evaluation.
PRIVATE __forceinline real vector3d_dot_product_components(real left, real direction_y,
	real up, real direction_z, real forward, real direction_x)
{
	real sum = left * direction_y;
	sum += up * direction_z;
	sum += forward * direction_x;
	return sum;
}

// Moves an object to a cutscene flag, turns it to face the flag's direction or does both.
// Moving an attached object detaches it first. Even a change of facing alone resets the object's
// velocities, refreshes its physics and can unhide it after a change of level section (BSP).
// @retail 0x29ffb0
void __stdcall hs_object_apply_cutscene_flag(long object_index, short cutscene_flag_index, bool move, bool turn)
{
	if (object_index != NONE)
	{
		s_slot_object_view *object = object_get(object_index);
		s_cutscene_flag *flag = &g_scenario->cutscene_flags[cutscene_flag_index];

		// Free the object from its parent or put it back into the map before moving it.
		if (move)
		{
			if (object->parent_index != NONE)
				object_detach_by_type(object_index);
			else
			{
				// The placement view exposes the bits for removal from the world and cluster membership.
				s_object_placement_flags_view *placement = (s_object_placement_flags_view *)object;
				if (TEST_FIELD_BIT(placement->is_removed_from_world))
				{
					s_object_placement_flags_view *placed = object_placement_flags_get(object_index);
					placed->is_removed_from_world = false;
					if (!TEST_FIELD_BIT(placed->is_in_clusters) && g_object_globals && g_object_globals->structure_loaded)
						object_add_to_clusters(object_index, 0);
				}
			}
		}

		// Build the flag axes in world space, even for a move that keeps the old facing.
		vector3f flag_forward;
		vector3f flag_up;
		vector3f view_forward;
		real cos_pitch = (real)cos(flag->pitch);
		flag_forward.i = (real)cos(flag->yaw) * cos_pitch;
		flag_forward.j = (real)sin(flag->yaw) * cos_pitch;
		flag_forward.k = (real)sin(flag->pitch);
		vector3f_get_up_for_forward(&flag_forward, &flag_up);
		object_reset_for_teleport(object_index);
		object_placement_restore_hidden(object_index);

		// Units also track their aim and the controlling player's view.
		s_unit_record *view_unit = (s_unit_record *)object_try_get(object_index, k_object_unit_mask);
		if (view_unit)
		{
			long controlling_player = NONE;
			// The repeated unit lookup matches the original's code.
			s_unit_record *unit = (s_unit_record *)object_try_get(object_index, k_object_unit_mask);
			if (unit)
				controlling_player = unit->controlling_player;
			if (view_unit->parent_index != NONE)
			{
				// The view uses the parent node's axes. The unit's goals stay in world space.
				s_slot_object_view *parent = object_get(view_unit->parent_index);
				transform4x3f node_inverse;
				// The object_node_matrix calculation stays written out to match the original's code.
				matrix4x3_invert((transform4x3f *)((byte *)parent + parent->node_matrices_offset)
					+ view_unit->attached_node_index, &node_inverse);
				view_forward.i = vector3d_dot_product_components(node_inverse.left.i, flag_forward.j,
					node_inverse.up.i, flag_forward.k, node_inverse.forward.i, flag_forward.i);
				view_forward.j = vector3d_dot_product_components(node_inverse.left.j, flag_forward.j,
					node_inverse.up.j, flag_forward.k, node_inverse.forward.j, flag_forward.i);
				view_forward.k = vector3d_dot_product_components(node_inverse.left.k, flag_forward.j,
					node_inverse.up.k, flag_forward.k, node_inverse.forward.k, flag_forward.i);
			}
			else
				view_forward = flag_forward;
			if (turn)
			{
				view_unit->facing_goal = flag_forward;
				view_unit->aim_goal = flag_forward;
				view_unit->look_goal = flag_forward;
			}

			// Player movement goes through the biped teleport checks.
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
					s_player_datum *player = PLAYER_DATUM_AT(controlling_player);
					if (player->user_index != NONE)
						player_control_point_view(player->user_index, &view_forward);
				}
			}
		}

		// Apply any position or axes still requested. A rejected position can mark the object for deletion.
		object_set_position_and_axes(object_index, move ? &flag->position : NULL,
			turn ? &flag_forward : NULL, turn ? &flag_up : NULL, NULL, false);
	}
}
