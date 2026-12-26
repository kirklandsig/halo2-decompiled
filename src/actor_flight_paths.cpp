// @flags /O2 /Ob1 /arch:SSE /Gr
/* Flying actors take a direct route when possible. Otherwise they follow groups of flight points
   linked to the firing area. Perches and landing sites need room for the arrival animation. */

#include "string_handles.h"
#include "base_definitions.h"
#include "globals.h"
#include "firing_position_ownership.h"
#include "path_point_positions.h"
#include "slot_handler.h"
#include "bit_vector.h"
#include "layout_checks.h"
#include <math.h>
#include <string.h>
#include "actor_flight_paths.h"
#include "vocalization_selection.h"
#include "flight_path_reachability.h"
#include "object_queries.h"
#include "character_tag_accessors.h"
#include "path_transitions.h"
#include "firing_position_approaches.h"
#include "actor_path_movement.h"

enum
{
	_flight_point_access_clear = 1,
	_flight_point_access_blocked = 2,
	_walk_forward = 0,
	_walk_backward,
	k_walk_direction_count,
	k_flight_point_cache_capacity = 30,
	k_flight_group_mask_words = 2,
	k_flight_point_mask_words = 1,
	k_flight_point_word_shift = 5,
	k_flight_point_bit_mask = 31,
	k_last_path_exclusion_mask = 32,
	k_firing_position_standing_flag = 0x40
};

#define k_maximum_real 3.402823466e38f
#define k_perch_approach_distance 1.5f

/* access_state is 0 untested, 1 clear and 2 blocked, as seen from the start of the route. */
struct s_flight_point_reachability
{
	short group_index;
	short point_index;
	short access_state;
};

struct s_flight_reachability_cache
{
	s_flight_point_reachability points[k_flight_point_cache_capacity];
	short point_count;
};
CHECK_SIZE(s_flight_reachability_cache, sizeof(s_flight_point_list));

// The structure holds ordered groups of points. Each firing area links to points in those groups.
struct s_flight_path_group
{
	long point_count;
	point3f *points;
};

struct s_flight_path_group_table
{
	byte unknown00[0x40];
	long group_count;
	s_flight_path_group *groups;
};

struct s_pathfinding_flight_block
{
	byte unknown00[0x6c];
	long flight_table_count;
	s_flight_path_group_table *flight_tables;
};

struct s_structure_flight_paths_view
{
	byte unknown00[0xc4];
	long pathfinding_count;
	s_pathfinding_flight_block *pathfinding;
};

struct s_area_flight_point_link
{
	short group_index;
	short point_index;
};

struct s_firing_area_flight_links
{
	byte unknown00[0x80];
	long link_count;
	s_area_flight_point_link *links;
};

struct s_flight_path_zone
{
	byte unknown00[0x24];
	short structure_index;
	byte unknown26[0xa];
	long area_count;
	s_firing_area_flight_links *areas;
};

// actor_plan_path passes the part of the actor beginning at has_valid_path.
struct s_flight_path_result
{
	bool is_valid;
	byte unknown01[3];
	s_path_node_position destination;
	long destination_node_index;
	real destination_distance;
	point3f start;
	short start_output_index;
	byte unknown2a[2];
	bool is_complete;
	char waypoint_count;
	// The route starts at index zero. This writer resets the index as a Boolean.
	bool current_waypoint_index;
	byte unknown2f;
	s_actor_point_entry steps[k_actor_path_step_count];
	long blocking_object_index;
	short obstacle_action;
	byte unknowna6[2];
	s_path_location location;
};

CHECK_OFFSET(s_flight_path_result, steps, 0x30);
CHECK_OFFSET(s_flight_path_result, blocking_object_index, 0xa0);
CHECK_OFFSET(s_flight_path_result, location, 0xa8);
CHECK_SIZE(s_flight_path_result, 0xc4);

// The squares are added in this order to match the original's code.
PRIVATE __forceinline real path_waypoint_distance_squared(point3f const *from, point3f const *to)
{
	real offset_x = to->x - from->x;
	real offset_y = to->y - from->y;
	real offset_z = to->z - from->z;
	return offset_x * offset_x + (offset_y * offset_y + offset_z * offset_z);
}

PRIVATE __forceinline void path_initialize_world_step(s_actor_point_entry *step, point3f const *position)
{
	step->type = NONE;
	step->surface_index = NONE;
	step->point.point = *position;
	step->point.output_index = NONE;
	step->node_index = NONE;
	step->unknown02 = 0;
}

PRIVATE __forceinline real path_waypoint_distance(point3f const *to, point3f const *from)
{
	real offset_x = to->x - from->x;
	real offset_y = to->y - from->y;
	real offset_z = to->z - from->z;
	return (real)sqrt(offset_z * offset_z + offset_y * offset_y + offset_x * offset_x);
}

// The search walks both ways from each group's linked point nearest the firing position.
// It compares straight distances from the start to a reachable entry, then to the last linked
// point passed and on to the firing position. The shortest detour wins.
// @retail 0x29e0f0
bool __stdcall path_find_firing_position_detour(point3f const *start_position, long ignored_object_index, s_reference firing_position,
	s_flight_reachability_cache *reachability, s_flight_path_result *route_out)
{
	short best_group = NONE;
	short best_entry_point = NONE;
	short best_exit_point = NONE;
	real best_distance = k_maximum_real;
	bool is_found = false;

	// Only a fixed firing position in this structure can use the area links.
	s_structure_flight_paths_view *structure = (s_structure_flight_paths_view *)g_loaded_level_section;
	s_pathfinding_flight_block *flight_block = NULL;
	if (structure->pathfinding_count > 0)
		flight_block = structure->pathfinding;
	if (flight_block && flight_block->flight_table_count > 0 &&
		!(firing_position.block_or_type & k_dynamic_firing_position_flag) && firing_position.block_or_type >= 0)
	{
		if (firing_position.block_or_type < g_scenario->zone_count)
		{
			s_firing_position_definition_view *position_definition = firing_position_resolve_reference(firing_position);
			if (position_definition)
			{
				s_flight_path_zone *zone = &((s_flight_path_zone *)g_scenario->zones)[(word)firing_position.block_or_type];
				if (position_definition->area_index >= 0 && position_definition->area_index < zone->area_count &&
				zone->structure_index == g_scenario_loaded_structure)
				{
					s_firing_area_flight_links *area_links = &zone->areas[position_definition->area_index];
					s_flight_path_group_table *group_table = flight_block->flight_tables;
					point3f marker_position;
					path_point_get_world_position((s_path_node_position const *)position_definition, &marker_position);

					// Consider each linked group once, even if several points lead into the area.
					dword visited_groups[k_flight_group_mask_words];
					memset(visited_groups, 0, sizeof(visited_groups));
					for (short area_link_index = 0; area_link_index < area_links->link_count; ++area_link_index)
					{
						long group;
						if (bit_vector_test(visited_groups, area_links->links[area_link_index].group_index))
							continue;
						group = area_links->links[area_link_index].group_index;
						if (group < 0 || group >= group_table->group_count)
							continue;
						bit_vector_set(visited_groups, group, true);

						// Mark the consecutive links for this group and find the one closest to the destination.
						dword linked_points[k_flight_point_mask_words] = {0};
						short first_linked_point = area_links->links[area_link_index].point_index;
						short last_linked_point = first_linked_point;
						short nearest_point = NONE;
						short first_cached_index = NONE;
						real nearest_distance_squared = k_maximum_real;
						s_flight_path_group *flight_group = &group_table->groups[group];
						for (short linked_index = area_link_index; linked_index < area_links->link_count &&
							area_links->links[linked_index].group_index == group; ++linked_index)
						{
							last_linked_point = area_links->links[linked_index].point_index;
							linked_points[last_linked_point >> k_flight_point_word_shift] |= 1 << (last_linked_point & k_flight_point_bit_mask);
							if (last_linked_point >= 0 && last_linked_point < flight_group->point_count)
							{
								real distance_squared = path_waypoint_distance_squared(&marker_position, &flight_group->points[last_linked_point]);
								if (nearest_distance_squared > distance_squared)
								{
									nearest_distance_squared = distance_squared;
									nearest_point = last_linked_point;
								}
							}
						}
						if (nearest_point == NONE)
							continue;
						/* The cache lists each group's points consecutively from point zero.
						   If the group is missing, NONE + current_point can still index another
						   group's entry. The bounds check below tests only the resulting index. */
						for (short cached_index = 0; cached_index < reachability->point_count; ++cached_index)
							if (reachability->points[cached_index].group_index == group)
							{
								first_cached_index = cached_index;
								break;
							}

						// Search outwards in both directions. Each linked point becomes a possible exit.
						short walk_step = 1;
						short current_point = nearest_point;
						for (short walk_index = 0; walk_index < k_walk_direction_count; ++walk_index)
						{
							bool has_improved = false;
							short exit_point = nearest_point;
							point3f *exit_position = &flight_group->points[nearest_point];
							real exit_distance = path_waypoint_distance(&marker_position, exit_position);
							short current_cached_index = first_cached_index + current_point;
							while (current_point >= 0 && current_point < flight_group->point_count)
							{
								if (has_improved &&
									((walk_index == _walk_forward && current_point > last_linked_point) ||
									(walk_index == _walk_backward && current_point < first_linked_point)))
									break;
								if (linked_points[current_point >> k_flight_point_word_shift] &
									(1 << (current_point & k_flight_point_bit_mask)))
								{
									exit_position = &flight_group->points[current_point];
									exit_point = current_point;
									/* The order of the sum matches the original's code. */
									vector3f to_marker;
									vector3d_from_points3d(exit_position, &marker_position, &to_marker);
									exit_distance = (real)sqrt(to_marker.k * to_marker.k + to_marker.i * to_marker.i + to_marker.j * to_marker.j);
								}

								// Test the segment from the start to this entry point only if the three legs beat the best distance so far.
								if (current_cached_index >= 0 && current_cached_index < reachability->point_count &&
									reachability->points[current_cached_index].access_state != _flight_point_access_blocked)
								{
									point3f *current_position = &flight_group->points[current_point];
									/* Score the straight entry-to-exit distance even when the route
									   will visit intervening points in the group. The order of both sums matches the original's code. */
									vector3f to_point;
									vector3f to_exit;
									vector3d_from_points3d(start_position, current_position, &to_point);
									vector3d_from_points3d(current_position, exit_position, &to_exit);
									real route_length = (real)sqrt(to_point.j * to_point.j + to_point.k * to_point.k + to_point.i * to_point.i) +
										(real)sqrt(to_exit.j * to_exit.j + to_exit.k * to_exit.k + to_exit.i * to_exit.i) +
										exit_distance;
									if (best_distance > route_length &&
										path_get_flight_point_access(current_cached_index, start_position, reachability,
											ignored_object_index) == _flight_point_access_clear)
									{
										best_distance = route_length;
										best_group = group;
										best_entry_point = current_point;
										best_exit_point = exit_point;
										has_improved = true;
									}
								}
								current_point += walk_step;
								current_cached_index = first_cached_index + current_point;
							}
							walk_step = -walk_step;
							current_point = nearest_point + walk_step;
						}
					}

					// Write the winning segment in flight order, from the reachable entry to the exit.
					if (best_group != NONE && best_entry_point != NONE && best_exit_point != NONE)
					{
						s_flight_path_group *chosen_group = &group_table->groups[best_group];
						short point_index = best_entry_point;
						short step_count = 0;
						do
						{
							s_actor_point_entry *step = &route_out->steps[step_count];
							path_initialize_world_step(step, &chosen_group->points[point_index]);
							++step_count;
							if (point_index == best_exit_point)
								break;
							point_index += best_exit_point > best_entry_point ? 1 : -1;
						} while (step_count < k_actor_path_step_count);
						/* The route is incomplete if all four steps go to flight points. */
						if (step_count < k_actor_path_step_count)
						{
							path_initialize_world_step(&route_out->steps[step_count], &marker_position);
							++step_count;
							route_out->is_complete = true;
						}
						else
							route_out->is_complete = false;
						route_out->waypoint_count = (byte)step_count;
						is_found = true;
					}
					else
					{
						is_found = false;
					}
				}
			}
		}
	}
	return is_found;
}

struct s_actor_flight_request
{
	short goal_type;
	byte unknown02[0xa];
	s_reference firing_position_reference;
	bool is_final_perch_approach;
	byte unknown11[0x18];
	bool has_facing_override;
	byte unknown2a[2];
	vector3f goal_facing;
};
CHECK_OFFSET(s_actor_flight_request, goal_facing, 0x2c);

// Aim for the start of the perch or landing animation when it can be placed.
// A clear segment needs no detour. If reachability is NULL, the search builds its own cache.
// The result says whether a route exists, even if the last step does not fit.
// @retail 0x29e730
bool __stdcall path_build_flight_route(s_actor_flight_request *request, long actor_index, point3f const *start_position,
	s_path_node_position const *requested_point, s_reference reference, s_flight_reachability_cache *reachability,
	long target_root_index, s_flight_path_result *route)
{
	bool has_approach_point = false;
	// Keep both actor lookups explicit for the original compiler, including the one on failure.
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * (long)sizeof(s_actor_view));

	// Ignore the root of the flying unit when testing flight clearance.
	long own_root_index;
	if (actor->unit_index != NONE)
		own_root_index = object_get_root(actor->unit_index);
	else
		own_root_index = NONE;
	memset(route, 0, sizeof(*route));
	s_path_node_position final_point;
	s_path_node_position approach_point;

	// Place the start of the perch animation relative to the firing position node.
	if (request->goal_type == _goal_perch)
	{
		/* The perch facing is horizontal. The animation starts facing along alignment_direction. */
		vector3f facing;
		vector3f alignment_direction;
		point3f animation_position;
		{
			point3f marker_position;
			if (!firing_position_get_perch_target(request->firing_position_reference, &marker_position, &facing))
				goto use_requested_point;
			if (!path_align_animation_starts(actor_index, _animation_perch_0, _animation_enter, _animation_mode_flying, _animation_idle,
				&marker_position, &facing, &animation_position, NULL, &alignment_direction, NULL))
				goto use_requested_point;
		}
		s_firing_position_definition_view *position_definition = firing_position_resolve_reference(request->firing_position_reference);
		vector3f relative_facing;
		if (!path_node_vector_from_world(((s_path_node_position *)position_definition)->output_index,
			&alignment_direction, &relative_facing))
			goto use_requested_point;
		if (!path_node_point_from_world(((s_path_node_position *)position_definition)->output_index,
			&animation_position, &final_point.point))
			goto use_requested_point;
		final_point.output_index = ((s_path_node_position *)position_definition)->output_index;
		point3f approach_position;
		/* The optional approach point lies 1.5 units from the animation start along the perch facing. */
		approach_position.x = animation_position.x + facing.i * k_perch_approach_distance;
		approach_position.y = animation_position.y + facing.j * k_perch_approach_distance;
		approach_position.z = animation_position.z + facing.k * k_perch_approach_distance;
		/* The final approach uses the animation's world facing even after the node conversion. */
		if (request->is_final_perch_approach)
		{
			request->has_facing_override = true;
			request->goal_facing = alignment_direction;
		}
		else if (path_node_point_from_world(((s_path_node_position *)position_definition)->output_index,
			&approach_position, &approach_point.point))
		{
			approach_point.output_index = final_point.output_index;
			has_approach_point = true;
		}
		goto plan_route;
	}

	// Standing positions take a landing animation unless the character has k_character_flying_flag.
	if (request->goal_type == _goal_firing_position)
	{
		long general_settings = character_general_settings_get(actor->character_index);
		if (!general_settings || (*(byte *)general_settings & k_character_flying_flag))
			goto use_requested_point;
		s_firing_position_definition_view *position_definition = firing_position_resolve_reference(request->firing_position_reference);
		if (!position_definition || !((byte)position_definition->flags & k_firing_position_standing_flag))
			goto use_requested_point;
		/* Landing uses world up for alignment_direction and discards the resulting facing. */
		vector3f facing;
		point3f marker_position;
		vector3f alignment_direction;
		point3f animation_position;
		if (!firing_position_get_landing_target(request->firing_position_reference, &marker_position, &alignment_direction))
			goto use_requested_point;
		if (!path_align_animation_starts(actor_index, _animation_mode_flying, _animation_land, _animation_mode_flying, _animation_idle,
			&marker_position, &alignment_direction, &animation_position, NULL, &facing, NULL))
			goto use_requested_point;
		if (!path_node_point_from_world(((s_path_node_position *)position_definition)->output_index,
			&animation_position, &final_point.point))
			goto use_requested_point;
		final_point.output_index = ((s_path_node_position *)position_definition)->output_index;
		goto plan_route;
	}
use_requested_point:
	final_point = *requested_point;
	has_approach_point = false;
plan_route:
	// Test in world coordinates but keep the destination relative to its node.
	point3f final_position;
	if (final_point.output_index != NONE)
	{
		if (!path_node_point_to_world(final_point.output_index, &final_point.point, &final_position))
			final_position = final_point.point;
	}
	else
		final_position = final_point.point;
	route->start = *start_position;
	route->destination = final_point;
	route->start_output_index = NONE;
	route->destination_node_index = NONE;
	route->current_waypoint_index = false;
	route->destination_distance = 0.0f;
	bool is_found;

	// A straight flight needs just the destination.
	if (path_is_flight_segment_clear(start_position, &final_position, own_root_index, target_root_index))
	{
		route->steps[0].type = NONE;
		route->steps[0].point = final_point;
		route->steps[0].node_index = NONE;
		route->steps[0].surface_index = NONE;
		route->waypoint_count = 1;
		route->is_complete = true;
		is_found = true;
	}
	else
	{
		if (REFERENCE_EQUAL(reference, g_firing_position_none) || (reference.block_or_type & k_dynamic_firing_position_flag))
		{
			is_found = false;
		}
		else
		{
			// Reuse the search cache, or collect the flight points linked to this area.
			s_flight_reachability_cache local_reachability;
			if (!reachability)
			{
				s_firing_position_definition_view *position_definition = firing_position_resolve_reference(reference);
				reachability = &local_reachability;
				local_reachability.point_count = 0;
				path_collect_area_flight_points((s_flight_point_list *)&local_reachability,
					reference.block_or_type, position_definition->area_index);
			}
			is_found = path_find_firing_position_detour(start_position, own_root_index, reference, reachability, route);

			// Replace the firing marker with the chosen destination point when the route reaches it.
			if (is_found && route->is_complete && route->waypoint_count > 0)
			{
				route->steps[route->waypoint_count - 1].type = NONE;
				route->steps[route->waypoint_count - 1].point = final_point;
				route->steps[route->waypoint_count - 1].node_index = NONE;
				route->steps[route->waypoint_count - 1].surface_index = NONE;
			}
		}
	}

	// Insert the perch approach before the destination. Defer the final step if the route is full.
	if (is_found && route->is_complete && has_approach_point)
	{
		short last_step_index = route->waypoint_count - 1;
		if (route->waypoint_count < k_actor_path_step_count)
		{
			route->steps[route->waypoint_count] = route->steps[route->waypoint_count - 1];
			++route->waypoint_count;
		}
		else
			route->is_complete = false;
		s_actor_point_entry *approach_step = &route->steps[last_step_index];
		approach_step->type = NONE;
		approach_step->surface_index = NONE;
		approach_step->point = approach_point;
		approach_step->node_index = NONE;
		approach_step->unknown02 = 0;
	}
	route->is_valid = is_found;
	if (!is_found)
	{
		/* A failed route advances path_exclusion_mask, which wraps to zero after 32. */
		short *path_exclusion_mask = (short *)(g_actors->data + (actor_index & 0xffff) * (long)sizeof(s_actor_view) +
			(long)offsetof(s_actor_view, path_exclusion_mask));
		if (++*path_exclusion_mask > k_last_path_exclusion_mask)
			*path_exclusion_mask = 0;
	}
	return route->is_valid;
}
