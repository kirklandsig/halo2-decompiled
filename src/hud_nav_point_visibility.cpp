// @flags /O1 /Gr
// Checks the line of sight from a local player's head to a scripted navigation point.

#include "collision_flags.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "globals.h"
#include "hud_nav_point_visibility.h"
#include "hud_scripted_waypoints.h"
#include "local_player_lookup.h"
#include "object_queries.h"
#include "collision_queries.h"

struct s_nav_point_trace_result
{
	byte unknown00[0x24];
	short material_type;
	byte unknown26[0x5c - 0x26];
};

// The trace ignores the target object and the root of the player's unit.
// @retail 0x24da18
long hud_nav_point_get_occlusion(point3f const *head, point3f const *target,
	long target_object_index, long local_player_index)
{
	s_nav_point_trace_result result;
	result.material_type = NONE;
	long object_index;
	if (local_player_is_active(local_player_index))
	{
		long player_index = player_get_index(local_player_index);
		object_index = PLAYER_DATUM_AT(player_index)->unit_index;
	}
	else
		object_index = NONE;
	if (object_index != NONE)
		object_index = object_get_root(object_index);
	return collision_trace_between_points(k_collision_sight_line_mask, head, target, object_index, target_object_index,
		(s_collision_test_result *)&result) ? _nav_point_blocked : _nav_point_in_sight;
}
