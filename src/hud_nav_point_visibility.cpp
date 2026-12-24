// @flags /O1 /Gr
// Checks the line of sight from a local player's head to a scripted navigation point.

#include "base_definitions.h"
#include "globals.h"

struct s_collision_test_result;
bool local_player_is_active(long local_player_index);
long player_get_index(long local_player_index);
long object_get_root(long object_index);
bool collision_trace_between_points(long flags, point3f const *point0, point3f const *point1,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);

struct s_nav_point_trace_result
{
	byte field_00[0x24];
	short material_type;
	byte field_26[0x5c - 0x26];
};

// The trace ignores the target object and the root of the player's unit.
// The waypoint stores 2 for a blocked sight line and 0 for a clear one.
// @retail 0x24da18
long hud_nav_point_get_occlusion(point3f const *point0, point3f const *point1,
	long ignore_unit_index, long local_player_index)
{
	s_nav_point_trace_result result;
	result.material_type = NONE;
	long object_index;
	if (local_player_is_active(local_player_index))
	{
		long player_index = player_get_index(local_player_index);
		object_index = *(long *)(g_player_records->data + (player_index & 0xffff) * 0x21c + 0x2c);
	}
	else
		object_index = NONE;
	if (object_index != NONE)
		object_index = object_get_root(object_index);
	return collision_trace_between_points(0x16808c2d, point0, point1, object_index, ignore_unit_index,
		(s_collision_test_result *)&result) ? 2 : 0;
}
