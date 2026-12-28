// @flags /O2 /arch:SSE /Gr
/* An actor strikes an obstacle that stands in its way. It aims the blow to a side with room for the obstacle, or else
   ahead, and times it so that it lands when the actor gets there. */

#include "object_kinds.h"
#include "unit_request_ticks.h"
#include "actor_behavior.h"
#include "actor_path_maneuvers.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "slot_handler.h"
#include "path_sector_traces.h"
#include "object_tag_definitions.h"
#include "actor_behavior_flee_projectile.h"
#include "actor_behavior_smash_obstacle.h"
#include "vector_magnitudes.h"
#include "pathfinding_surfaces.h"
#include "unit_requests.h"
#include "unit_animation_access.h"
#include "character_tag_accessors.h"
#include "ai_path_locations.h"
#include "unit_animation_control.h"

enum
{
	_smash_ahead = 0,
	_smash_left = 1,
	_smash_right = 2,
	// Bit 10 of s_pathfinding_edge::flags, in the high byte. In actor_driver_pursuit_and_ramming.cpp the same bit,
	// k_edge_stops_ram_flag, ends a ram.
	k_smash_passable_edge_high_flag = 4
};

#define k_smash_side_probe_distance 1.5f
#define k_smash_side_offset_fraction 0.6f
#define k_smash_facing_cosine 0.95f
#define k_smash_minimum_side_reach 0.5f
#define k_smash_event_distance_scale 1.33f
#define k_smash_fallback_distance 0.4f

// Checks whether there is room to shove the obstacle to one side and reports the available reach
// even if that side is blocked. The caller passes the obstacle's ground point as origin.
// An edge with bit 10 set counts as open and gives the full k_smash_side_probe_distance.
// @retail 0x2556b0
bool actor_obstacle_side_is_clear(point3f const *origin, vector3f const *direction, long sector_index, real *reach)
{
	s_pathfinding_data *pathfinding = pathfinding_get_current_block();
	s_path_trace_result trace;
	path_trace_sectors(pathfinding, origin, sector_index, NONE, direction,
		k_smash_side_probe_distance, NULL, &trace);
	if (trace.blocked)
	{
		long blocking_edge = trace.edge_index;
		if (blocking_edge >= 0 && blocking_edge < pathfinding->edge_count)
		{
			s_pathfinding_edge const *edge = pathfinding->edges + blocking_edge;
			if (edge->flag_bytes[1] & k_smash_passable_edge_high_flag)
			{
				trace.distance = k_smash_side_probe_distance;
				trace.blocked = false;
			}
		}
	}
	if (reach)
	{
		*reach = trace.distance;
	}
	return !trace.blocked;
}

short __stdcall actor_behavior_smash_obstacle_trigger(long actor_index, s_slot *slot);

// The mask is 0 here and is set at startup to alert states 3 to 9 on foot.
// The PC version sets it in port_startup_values.h.
s_slot_trigger_handler g_actor_behavior_smash_obstacle =
{
	_behavior_smash_obstacle, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_smash_obstacle_trigger
};

// Requests a blow when the actor is close enough to strike the obstacle without stopping.
// Always returns NONE so the movement behavior continues, even when the actor strikes.
// The behavior for fleeing a stuck projectile uses the same value when it ends.
// @retail 0x255740
short __stdcall actor_behavior_smash_obstacle_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->blocking_object_index != NONE && actor->obstacle_action == _obstacle_smash)
	{
		long unit_index = actor->unit_index;
		if (!unit_animation_blocks_new_action(unit_index) && actor->is_moving)
		{
			long obstacle_index = actor->blocking_object_index;
			s_slot_object_view *obstacle = object_get(obstacle_index);

			// Compare the path with the facing in the horizontal plane. On a route, path_direction is the whole offset
			// to the current waypoint, so path_length is the distance to it.
			vector3f path_heading = actor->path_direction;
			path_heading.k = 0.f;
			vector3f facing = actor->forward;
			facing.k = 0.f;
			real path_length = vector3f_normalize_get_length(&path_heading);
			real facing_length = 0.f;
			if (path_length > 0.f)
				facing_length = vector3f_normalize_get_length(&facing);
			if (facing_length > 0.f)
			{
				// The obstacle must lie ahead and close enough to the middle of the path.
				// Its center must be less than both radii beyond the waypoint.
				real actor_radius =
					((s_character_movement_view *)character_movement_settings_get(actor->character_index))->radius;
				vector3f obstacle_offset;
				vector3d_from_points3d(&actor->position, &obstacle->bounds_center, &obstacle_offset);
				real forward_distance = dot3f(&obstacle_offset, &path_heading);
				if (forward_distance > 0.f)
				{
					real obstacle_radius = obstacle->bounds_radius;
					if (obstacle_radius + actor_radius + path_length > forward_distance)
					{
						vector3f left_direction;
						left_direction.i = 0.f - path_heading.j;
						left_direction.j = path_heading.i;
						left_direction.k = 0.f;
						real side_offset = dot3f(&obstacle_offset, &left_direction);
						if (fabs(side_offset) < (obstacle_radius + actor_radius) * k_smash_side_offset_fraction)
						{
							// Subtract a biped's physics radius and the obstacle radius from the forward distance.
							s_slot_object_view *unit = object_get(actor->unit_index);
							if (unit->type == _object_kind_biped)
								forward_distance -=
									((s_biped_definition *)g_tag_instances[unit->tag_index & k_tag_index_mask].bytes)->biped.physics.radius;
							forward_distance -= obstacle->bounds_radius;
							if (dot3f(&facing, &path_heading) > k_smash_facing_cosine)
							{
								// Shove the obstacle to the side of the path it already lies on if that side is clear.
								// Otherwise, if either reach exceeds k_smash_minimum_side_reach, add the obstacle's
								// offset toward each side to the reach on that side. The larger sum wins, right on a
								// tie. If neither reach is long enough, strike ahead.
								short smash_side;
								{
									real left_reach = 0.f;
									real right_reach = 0.f;
									long obstacle_sector;
									s_location_view obstacle_location;
									path_find_root_ground_point(obstacle_index, &obstacle_sector, &obstacle_location);
									vector3f right_direction;
									right_direction.i = left_direction.i * -1.f;
									right_direction.j = left_direction.j * -1.f;
									right_direction.k = left_direction.k * -1.f;
									if (actor_obstacle_side_is_clear(&obstacle_location.point.point, &left_direction,
										obstacle_sector, &left_reach) && side_offset > 0.f)
										smash_side = _smash_left;
									else
									{
										if (actor_obstacle_side_is_clear(&obstacle_location.point.point, &right_direction,
											obstacle_sector, &right_reach) && side_offset < 0.f)
											smash_side = _smash_right;
										else if ((left_reach > right_reach ? left_reach : right_reach) >
											k_smash_minimum_side_reach)
										{
											left_reach += side_offset;
											right_reach -= side_offset;
											smash_side = left_reach > right_reach ? _smash_left : _smash_right;
										}
										else
											smash_side = _smash_ahead;
									}
								}

								// A straight blow uses the left animation for timing.
								long animation_name;
								switch (smash_side)
								{
								case _smash_ahead:
								case _smash_left:
									animation_name = _animation_smash_ahead_or_left;
									break;
								case _smash_right:
									animation_name = _animation_smash_right;
									break;
								}

								// Allow for travel before impact. Use a fixed reach if the animation lookup fails.
								short event_ticks, duration_ticks;
								real event_distance, total_distance;
								if (unit_animation_get_timing(actor->unit_index, _string_id_current, animation_name,
									&event_ticks, &event_distance, &duration_ticks, &total_distance)
									? event_distance * k_smash_event_distance_scale > forward_distance
									: k_smash_fallback_distance > forward_distance)
								{
									s_unit_request request;
									request.obstacle.mode = smash_side;
									request.obstacle.target_index = actor->blocking_object_index;
									request.type = _unit_request_smash_obstacle;
									unit_request_dispatch(actor->unit_index, &request);
								}
							}
						}
					}
				}
			}
		}
	}
	return g_actor_behavior_flee_projectile_done;
}
