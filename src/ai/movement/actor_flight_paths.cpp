// @flags /O2 /Ob1 /arch:SSE /Gr
/* Plans the route of a flying actor to its goal, at most four points long.
   Begin at path_build_flight_route. It first tries a straight flight to the destination or to the start
   of a perch or landing animation. If the way is blocked, path_find_firing_position_detour
   looks for a route through flight points linked to the firing area.
   A firing area is a group of firing positions, the places from which actors fight. Flight points are
   places in the air, kept in ordered groups, by which a flying actor can reach the area.
   A node binding ties a point to a moving object. Unbound points use world coordinates. */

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
#include "path_node_bindings.h"
#include "flight_path_reachability.h"
#include "object_queries.h"
#include "character_tag_accessors.h"
#include "path_transitions.h"
#include "firing_position_approaches.h"
#include "scenario_squads.h"
#include "actor_path_movement.h"

enum
{
	_walk_forward = 0,
	_walk_backward,
	k_walk_direction_count,
	k_flight_point_mask_words = 1,
	k_flight_point_word_shift = 5,
	k_flight_point_bit_mask = 31
};

#define k_perch_approach_distance 1.5f

// The route as path_build_flight_route writes it into the actor.
// Like s_actor_route_view, this view starts at s_actor_view::has_valid_path.
// Flight writes the start point and its node binding separately. s_path_result_view writes the whole node.
struct s_flight_path_result
{
	bool has_valid_path;
	byte unknown01[3];
	s_path_node_position path_destination;
	long path_destination_sector_index;
	real path_destination_gap;
	point3f path_start;
	short path_start_binding_index;
	byte unknown2a[2];
	bool is_path_complete;
	char path_count;
	// The route starts at index zero. This writer resets the index as a Boolean.
	bool path_index;
	byte unknown2f;
	s_actor_point_entry path_entries[k_actor_path_step_count];
	long blocking_object_index;
	short obstacle_action;
	byte unknowna6[2];
	s_path_link_exclusions link_exclusions;
};

CHECK_OFFSET(s_flight_path_result, path_entries, 0x30);
CHECK_OFFSET(s_flight_path_result, blocking_object_index, 0xa0);
CHECK_OFFSET(s_flight_path_result, link_exclusions, 0xa8);
CHECK_SIZE(s_flight_path_result, 0xc4);

// Return the squared distance between two waypoints.
// The squares are added in this order to match the original's code.
PRIVATE __forceinline real path_waypoint_distance_squared(point3f const *from, point3f const *to)
{
	real offset_x = to->x - from->x;
	real offset_y = to->y - from->y;
	real offset_z = to->z - from->z;
	return offset_x * offset_x + (offset_y * offset_y + offset_z * offset_z);
}

// Sets a waypoint in world coordinates with no node binding, surface or sector.
PRIVATE __forceinline void path_initialize_world_step(s_actor_point_entry *step, point3f const *position)
{
	step->type = NONE;
	step->link_index = NONE;
	step->point.point = *position;
	step->point.binding_index = NONE;
	step->sector_index = NONE;
	step->unused_step_value = 0;
}

// Returns the straight-line distance between waypoints in world units.
PRIVATE __forceinline real path_waypoint_distance(point3f const *to, point3f const *from)
{
	real offset_x = to->x - from->x;
	real offset_y = to->y - from->y;
	real offset_z = to->z - from->z;
	return (real)sqrt(offset_z * offset_z + offset_y * offset_y + offset_x * offset_x);
}

// Return true if the search finds a detour to a fixed firing position, even if only part of it fits
// into the four steps of the route. A fixed position belongs to a scenario zone, not to a dynamic set.
// flight_point_cache lists the flight points and records whether the straight way to each one is clear.
// The search uses groups of flight points linked to the firing position's area.
// It walks both ways from each group's nearest linked point. It favors the shortest sum
// of straight distances from the start to an entry the cache rates as reachable, then to the exit
// and on to the firing position.
// @retail 0x29e0f0
bool __stdcall path_find_firing_position_detour(point3f const *start_position, long ignored_object_index, s_reference firing_spot,
	s_flight_point_list *flight_point_cache, s_flight_path_result *route_out)
{
	short best_group = NONE;
	short best_entry_point = NONE;
	short best_exit_point = NONE;
	real best_distance = k_real_max;
	bool is_found = false;

	// Only a fixed firing position in this structure can use the area links.
	s_structure_bsp_tag *structure = g_loaded_level_section;
	s_firing_position_flight_tables *flight_block = NULL;
	// The flight tables occupy part of the structure's pathfinding data.
	if (structure->pathfinding_count > 0)
		flight_block = (s_firing_position_flight_tables *)structure->pathfinding;
	if (flight_block && flight_block->flight_table_count > 0 &&
		!(firing_spot.block_or_type & k_dynamic_firing_position_flag) && firing_spot.block_or_type >= 0)
	{
		if (firing_spot.block_or_type < g_scenario->zone_count)
		{
			s_firing_position_definition_view *position_definition = firing_position_resolve_reference(firing_spot);
			if (position_definition)
			{
				s_scenario_firing_zone *zone = &g_scenario->candidate_zones[(word)firing_spot.block_or_type];
				if (position_definition->area_index >= 0 && position_definition->area_index < zone->area_count &&
					zone->structure_index == g_scenario_loaded_structure)
				{
					s_firing_area *area_links = &zone->areas[position_definition->area_index];
					s_flight_group_directory *group_table = flight_block->flight_tables;
					point3f firing_point;
					path_point_get_world_position(&position_definition->point, &firing_point);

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
						real nearest_distance_squared = k_real_max;
						s_flight_group_descriptor *flight_group = &group_table->groups[group];
						for (short linked_index = area_link_index; linked_index < area_links->link_count &&
							area_links->links[linked_index].group_index == group; ++linked_index)
						{
							last_linked_point = area_links->links[linked_index].point_index;
							linked_points[last_linked_point >> k_flight_point_word_shift] |= 1 << (last_linked_point & k_flight_point_bit_mask);
							if (last_linked_point >= 0 && last_linked_point < flight_group->point_count)
							{
								real distance_squared = path_waypoint_distance_squared(&firing_point, &flight_group->points[last_linked_point]);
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
						for (short cached_index = 0; cached_index < flight_point_cache->point_count; ++cached_index)
							if (flight_point_cache->points[cached_index].group_index == group)
							{
								first_cached_index = cached_index;
								break;
							}

						// Walk both ways from the link nearest the destination. Pair each possible entry
						// with the most recent linked point as its exit, initially the nearest link.
						// A linked entry is its own exit. After improving the best route, stop at
						// the first point past the outermost link in this direction. Otherwise keep
						// testing entries to the end of the group.
						short walk_step = 1;
						short current_point = nearest_point;
						for (short walk_index = 0; walk_index < k_walk_direction_count; ++walk_index)
						{
							bool has_improved = false;
							short exit_point = nearest_point;
							point3f *exit_position = &flight_group->points[nearest_point];
							real exit_distance = path_waypoint_distance(&firing_point, exit_position);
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
									vector3f to_firing_point;
									vector3d_from_points3d(exit_position, &firing_point, &to_firing_point);
									exit_distance = (real)sqrt(to_firing_point.k * to_firing_point.k + to_firing_point.i * to_firing_point.i + to_firing_point.j * to_firing_point.j);
								}

								// Test the segment from the start to this entry point only if the three legs beat the best distance so far.
								if (current_cached_index >= 0 && current_cached_index < flight_point_cache->point_count &&
									flight_point_cache->points[current_cached_index].access_state != _flight_point_access_blocked)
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
										path_get_flight_point_access(current_cached_index, start_position, flight_point_cache,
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

					// Write as much of the winning segment as fits, from the reachable entry toward the exit.
					if (best_group != NONE && best_entry_point != NONE && best_exit_point != NONE)
					{
						s_flight_group_descriptor *chosen_group = &group_table->groups[best_group];
						short point_index = best_entry_point;
						short step_count = 0;
						do
						{
							s_actor_point_entry *step = &route_out->path_entries[step_count];
							path_initialize_world_step(step, &chosen_group->points[point_index]);
							++step_count;
							if (point_index == best_exit_point)
								break;
							point_index += best_exit_point > best_entry_point ? 1 : -1;
						} while (step_count < k_actor_path_step_count);
						/* The route is incomplete if all four steps go to flight points. */
						if (step_count < k_actor_path_step_count)
						{
							path_initialize_world_step(&route_out->path_entries[step_count], &firing_point);
							++step_count;
							route_out->is_path_complete = true;
						}
						else
							route_out->is_path_complete = false;
						route_out->path_count = (byte)step_count;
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

// The movement goal inside the actor, starting at s_actor_view::goal_type.
// The unknown bytes hold goal fields that the flight planner does not use.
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

// Builds a flight route and returns true if a route exists, even if the last step does not fit.
// Tries a direct flight first. If the way is blocked, a fixed firing position allows a detour
// through flight points. Uses the perch or landing animation's start when available.
// A final perch approach can override the facing.
// @retail 0x29e730
bool __stdcall path_build_flight_route(s_actor_flight_request *request, long actor_index, point3f const *start_position,
	s_path_node_position const *requested_point, s_reference detour_firing_position,
	s_flight_point_list *flight_point_cache, long ignored_target_index, s_flight_path_result *route)
{
	bool has_approach_point = false;
	// Both actor lookups, including the one on failure, are written out to match the original's code.
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * (long)sizeof(s_actor_view));

	// Both the direct test and the detour search ignore the flying unit's root.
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
			point3f firing_point;
			if (!firing_position_get_perch_target(request->firing_position_reference, &firing_point, &facing))
				goto use_requested_point;
			if (!path_align_animation_starts(actor_index, _animation_perch_0, _animation_enter, _animation_mode_flying, _animation_idle,
				&firing_point, &facing, &animation_position, NULL, &alignment_direction, NULL))
				goto use_requested_point;
		}
		s_firing_position_definition_view *position_definition = firing_position_resolve_reference(request->firing_position_reference);
		vector3f relative_facing;
		if (!path_node_vector_from_world(position_definition->binding_index,
			&alignment_direction, &relative_facing))
			goto use_requested_point;
		if (!path_node_point_from_world(position_definition->binding_index,
			&animation_position, &final_point.point))
			goto use_requested_point;
		final_point.binding_index = position_definition->binding_index;
		point3f approach_position;
		/* The optional approach point lies 1.5 units from the animation start along the perch facing. */
		approach_position.x = animation_position.x + facing.i * k_perch_approach_distance;
		approach_position.y = animation_position.y + facing.j * k_perch_approach_distance;
		approach_position.z = animation_position.z + facing.k * k_perch_approach_distance;
		/* actor_update_flight_movement sets is_final_perch_approach when the actor reaches a waypoint
		   before the last one. The next route then needs no approach point.
		   The final approach uses the animation's world facing even after the node conversion. */
		if (request->is_final_perch_approach)
		{
			request->has_facing_override = true;
			request->goal_facing = alignment_direction;
		}
		else if (path_node_point_from_world(position_definition->binding_index,
			&approach_position, &approach_point.point))
		{
			approach_point.binding_index = final_point.binding_index;
			has_approach_point = true;
		}
		goto plan_route;
	}

	// At a standing firing position, only characters with the flying flag clear try to land.
	if (request->goal_type == _goal_firing_position)
	{
		s_actor_creation_definition const *general_settings = character_general_settings_get(actor->character_index);
		if (!general_settings || (general_settings->flags & k_character_flying_flag))
			goto use_requested_point;
		s_firing_position_definition_view *position_definition = firing_position_resolve_reference(request->firing_position_reference);
		if (!position_definition || !(position_definition->flags_low & k_firing_position_standing_flag))
			goto use_requested_point;
		/* Landing uses world up for alignment_direction and discards the resulting facing. */
		vector3f facing;
		point3f firing_point;
		vector3f alignment_direction;
		point3f animation_position;
		if (!firing_position_get_landing_target(request->firing_position_reference, &firing_point, &alignment_direction))
			goto use_requested_point;
		if (!path_align_animation_starts(actor_index, _animation_mode_flying, _animation_land, _animation_mode_flying, _animation_idle,
			&firing_point, &alignment_direction, &animation_position, NULL, &facing, NULL))
			goto use_requested_point;
		if (!path_node_point_from_world(position_definition->binding_index,
			&animation_position, &final_point.point))
			goto use_requested_point;
		final_point.binding_index = position_definition->binding_index;
		goto plan_route;
	}
use_requested_point:
	final_point = *requested_point;
	has_approach_point = false;
plan_route:
	// Test in world coordinates but keep the destination relative to its node.
	point3f final_position;
	if (final_point.binding_index != NONE)
	{
		if (!path_node_point_to_world(final_point.binding_index, &final_point.point, &final_position))
			final_position = final_point.point;
	}
	else
		final_position = final_point.point;
	route->path_start = *start_position;
	route->path_destination = final_point;
	route->path_start_binding_index = NONE;
	route->path_destination_sector_index = NONE;
	route->path_index = 0;
	route->path_destination_gap = 0.0f;
	bool is_found;

	// A straight flight starts with just the destination, before any perch approach is added.
	if (path_is_flight_segment_clear(start_position, &final_position, own_root_index, ignored_target_index))
	{
		route->path_entries[0].type = NONE;
		route->path_entries[0].point = final_point;
		route->path_entries[0].sector_index = NONE;
		route->path_entries[0].link_index = NONE;
		route->path_count = 1;
		route->is_path_complete = true;
		is_found = true;
	}
	else
	{
		if (REFERENCE_EQUAL(detour_firing_position, g_firing_position_none) ||
			(detour_firing_position.block_or_type & k_dynamic_firing_position_flag))
		{
			is_found = false;
		}
		else
		{
			// Reuse the search cache, or collect the flight points linked to this area.
			s_flight_point_list local_flight_points;
			if (!flight_point_cache)
			{
				s_firing_position_definition_view *position_definition =
					firing_position_resolve_reference(detour_firing_position);
				flight_point_cache = &local_flight_points;
				local_flight_points.point_count = 0;
				path_collect_area_flight_points(&local_flight_points,
					detour_firing_position.block_or_type, position_definition->area_index);
			}
			is_found = path_find_firing_position_detour(start_position, own_root_index,
				detour_firing_position, flight_point_cache, route);

			// A complete detour ends at the firing position. Replace that step with the chosen destination.
			if (is_found && route->is_path_complete && route->path_count > 0)
			{
				route->path_entries[route->path_count - 1].type = NONE;
				route->path_entries[route->path_count - 1].point = final_point;
				route->path_entries[route->path_count - 1].sector_index = NONE;
				route->path_entries[route->path_count - 1].link_index = NONE;
			}
		}
	}

	// Insert the perch approach before the destination. Defer the final step if the route is full.
	if (is_found && route->is_path_complete && has_approach_point)
	{
		short last_step_index = route->path_count - 1;
		if (route->path_count < k_actor_path_step_count)
		{
			route->path_entries[route->path_count] = route->path_entries[route->path_count - 1];
			++route->path_count;
		}
		else
			route->is_path_complete = false;
		s_actor_point_entry *approach_step = &route->path_entries[last_step_index];
		approach_step->type = NONE;
		approach_step->link_index = NONE;
		approach_step->point = approach_point;
		approach_step->sector_index = NONE;
		approach_step->unused_step_value = 0;
	}
	route->has_valid_path = is_found;
	if (!is_found)
	{
		// Ground searches use the low bits of path_exclusion_mask to avoid links from an earlier route.
		// Some behaviors drop a firing position when the mask reaches a limit.
		// Clearing the route clears this mask too, so each failed flight leaves it at one as in the original.
		// Failed flights alone never reach a limit above one.
		short *path_exclusion_mask = &((s_actor_view *)(g_actors->data +
			(actor_index & k_record_pool_index_mask) * (long)sizeof(s_actor_view)))->path_exclusion_mask;
		if (++*path_exclusion_mask > k_last_path_exclusion_mask)
			*path_exclusion_mask = 0;
	}
	return route->has_valid_path;
}
