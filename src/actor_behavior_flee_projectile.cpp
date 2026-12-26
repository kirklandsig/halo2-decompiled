// @flags /O2 /arch:SSE /Gr
/* An actor with a projectile stuck to its unit runs about in panic. Start at actor_behavior_flee_projectile_start.
   Also holds the trigger for smashing an obstacle in the actor's path and the checks for a safe grenade
   throw, which begin at actor_plan_grenade_throw. */

#include "data_array.h"
#include "object_kinds.h"
#include "unit_request_ticks.h"
#include "unit_record.h"
#include "actor_behavior.h"
#include "ai_team_sides.h"
#include "ai_clumps.h"
#include "animation_state.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "object_datum.h"
#include "slot_handler.h"
#include "ai_object_iterators.h"
#include "path_sector_traces.h"
#include "animation_graph_lookups.h"
#include "object_tag_definitions.h"
#include "axis_rotation.h"
#include "actor_behavior_flee_projectile.h"
#include "vocalization_selection.h"
#include "render_light_setup.h"
#include "ai_clump_iterators.h"
#include "pathfinding_surfaces.h"
#include "unit_object_type.h"
#include "unit_requests.h"
#include "simulation_entity_create.h"
#include "view_projection_and_weather.h"
#include "unit_animation_access.h"
#include "character_tag_accessors.h"
#include "actor_targeting.h"
#include "actor_grenade_preparation.h"
#include "ai_path_locations.h"
#include "unit_animation_control.h"

enum
{
	k_flee_seconds = 10,
	k_flee_direction_count = 8,
	k_unit_wander_flag = 0x200000,
	_animation_mode_retreat = 0x4000089,
	_obstacle_action_smash = 2,
	_smash_ahead = 0,
	_smash_left = 1,
	_smash_right = 2,
	k_smash_passable_edge_high_flag = 4
};

#define k_flee_trace_distance 5.f
#define k_flee_inverse_trace_distance 0.2f
#define k_flee_after_detachment_seconds 0.5f
#define k_smash_side_probe_distance 1.5f
#define k_smash_side_offset_fraction 0.6f
#define k_smash_facing_cosine 0.95f
#define k_smash_minimum_side_reach 0.5f
#define k_smash_event_distance_scale 1.33f
#define k_smash_fallback_distance 0.4f

struct s_flee_projectile_slot
{
	s_slot_header header;
	short remaining_ticks;
	byte unknown0e[2];
	vector3f run_direction;
	real unknown1c;
};

CHECK_SIZE(s_flee_projectile_slot, 0x20);
CHECK_OFFSET(s_flee_projectile_slot, remaining_ticks, 0xc);
CHECK_OFFSET(s_flee_projectile_slot, run_direction, 0x10);
CHECK_OFFSET(s_animation_state, graph_tag_index, 0x68);
CHECK_OFFSET(s_animation_state, stored_names.mode, 0x70);
CHECK_OFFSET(s_animation_state, stored_names.weapon_type, 0x78);

short g_actor_behavior_flee_projectile_done = NONE;
short g_actor_behavior_flee_projectile_continue = k_actor_result_continue;

short __stdcall actor_behavior_flee_projectile_priority(long actor_index);
short __stdcall actor_behavior_flee_projectile_evaluate(long actor_index, s_slot *slot, bool active);
bool __stdcall actor_behavior_flee_projectile_start(long actor_index, s_slot *slot);
void __stdcall actor_behavior_flee_projectile_stop(long actor_index, s_slot *slot);
void __stdcall actor_behavior_flee_projectile_update_movement(long actor_index, s_slot *slot);

s_slot_handler_2 g_actor_behavior_flee_projectile =
{
	{
		_behavior_flee_projectile, _slot_with_callbacks, NONE, k_initial_decision_stamp, 0,
		actor_behavior_flee_projectile_priority, actor_behavior_flee_projectile_evaluate,
		actor_behavior_flee_projectile_start, actor_behavior_flee_projectile_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	slot_start_true, 0, actor_behavior_flee_projectile_update_movement
};

// Gives fleeing high priority whenever the actor has a unit.
// @retail 0x2551c0
short __stdcall actor_behavior_flee_projectile_priority(long actor_index)
{
	short priority = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);
	priority = actor->unit_index == NONE ? priority : k_flee_request_priority;
	return priority;
}

// Weight the fraction of the trace completed by how closely the turn follows the original heading.
static inline real direction_score(vector3f const *forward_direction, vector3f const *turned_direction, real distance)
{
	// Keep both pointer copies for the original compiler.
	vector3f const *forward = forward_direction;
	vector3f const *direction = turned_direction;
	real alignment = dot3f(forward, direction) + 1.f;
	real reach = distance * k_flee_inverse_trace_distance;
	return alignment * reach;
}

// Starts up to ten seconds of wandering with the actor's horizontal heading as a fallback. With ground contact and
// a valid sector, the actor tries eight directions and favors open paths close to its forward direction.
// If none scores above zero it keeps the initial heading.
// @retail 0x2551f0
bool __stdcall actor_behavior_flee_projectile_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_flee_projectile_slot *state = (s_flee_projectile_slot *)slot;
	bool result = false;

	if (actor->unit_index == NONE)
	{
		goto done;
	}

	// The horizontal heading is the fallback. The traces below start from the full forward vector.
	state->remaining_ticks = g_game_time_globals->ticks_per_second * k_flee_seconds;
	state->run_direction = actor->forward;
	state->run_direction.k = 0.f;
	if (vector3f_normalize_get_length(&state->run_direction) > 0.f)
	{
		if (path_can_use_ground_contact(actor->unit_index))
		{
			actor_update_path_location(actor_index);
			if (actor->path_location.sector_index != NONE)
			{
				s_pathfinding_data *pathfinding = (s_pathfinding_data *)pathfinding_get_current_block();
				real best_score = 0.f;
				bool found = false;
				vector3f forward;
				vector3f best_direction;

				// Test one full turn in eighths in the path node frame.
				path_node_vector_from_world(actor->path_location.point.output_index, &actor->forward, &forward);
				for (short turn = 0; turn < k_flee_direction_count; turn++)
				{
					real angle = (real)turn * k_unit_eighth_turn;
					vector3f direction = forward;
					s_path_trace_result trace;

					vector3d_rotate_about_axis(&direction, g_real_math_up3d, (real)sin(angle), (real)cos(angle));
					path_trace_sectors(actor->path_location.sector_index, &actor->path_location.point.point, &trace, pathfinding,
						&actor->path_location.point.point, NONE, &direction, k_flee_trace_distance, 0);

					real score = direction_score(&forward, &direction, trace.distance);
					if (score > best_score)
					{
						best_score = score;
						best_direction = direction;
						found = true;
					}
				}

				if (found)
				{
					// The winning direction goes through the same world-to-node conversion a second time.
					path_node_vector_from_world(actor->path_location.point.output_index, &best_direction, &state->run_direction);
				}
			}
		}

		// Start wandering and release any pose that would keep the unit in place.
		unit_begin_wandering(actor->unit_index);
		s_unit_record *unit = (s_unit_record *)object_get(actor->unit_index);
		if (UNIT_ACTIONS_GET(unit)->pose_mode != _unit_pose_none)
		{
			unit_request_by_type(actor->unit_index, _unit_request_exit_pose);
		}
		result = true;
	}
done:
	return result;
}

// Ends the unit's wandering when the actor stops fleeing.
// @retail 0x255520
void __stdcall actor_behavior_flee_projectile_stop(long actor_index, s_slot *slot)
{
	dword *flags = &handler_object_get(actor_get(actor_index)->unit_index)->unit_flags;
	*flags &= ~k_unit_wander_flag;
}

// Ends the flight when the timer runs out. Once the last projectile comes loose, the actor runs for
// at most another half second.
// @retail 0x255570
short __stdcall actor_behavior_flee_projectile_evaluate(long actor_index, s_slot *slot, bool candidate_slot)
{
	s_flee_projectile_slot *state = (s_flee_projectile_slot *)slot;
	short result = g_actor_behavior_flee_projectile_continue;

	state->remaining_ticks--;
	if (state->remaining_ticks <= 0)
	{
		return g_actor_behavior_flee_projectile_done;
	}

	if (state->remaining_ticks > real_to_long(g_game_time_globals->ticks_per_second * k_flee_after_detachment_seconds))
	{
		s_actor_view *actor = actor_get(actor_index);

		if (actor->unit_index != NONE)
		{
			long child_index = handler_object_get(actor->unit_index)->first_child_index;

			while (child_index != NONE)
			{
				s_handler_object_view *child = handler_object_get(child_index);
				if (child->type == _object_kind_projectile)
				{
					return result;
				}
				child_index = child->next_object_index;
			}

			state->remaining_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_flee_after_detachment_seconds);
		}
	}

	return result;
}

// Run directly along the chosen heading without planning a route.
// @retail 0x255660
void __stdcall actor_behavior_flee_projectile_update_movement(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_flee_projectile_slot *state = (s_flee_projectile_slot *)slot;

	actor->direct_movement_vector = state->run_direction;
	actor->requested_animation_mode = _animation_mode_retreat;
	actor->has_direct_movement = true;
}

// Checks whether there is room to shove the obstacle to one side and reports the available reach
// even if that side is blocked. A swing can pass an edge with bit 10 set.
// @retail 0x2556b0
bool actor_obstacle_side_is_clear(point3f const *origin, vector3f const *direction, long sector_index, real *reach)
{
	s_pathfinding_data *pathfinding = (s_pathfinding_data *)pathfinding_get_current_block();
	s_sector_trace_result trace;
	path_trace_sectors(pathfinding, origin, sector_index, NONE, direction,
		k_smash_side_probe_distance, NULL, (s_path_trace_result *)&trace);
	if (trace.blocked)
	{
		long blocking_edge = trace.edge_index;
		if (blocking_edge >= 0 && blocking_edge < *(long *)pathfinding->edge_count)
		{
			s_pathfinding_edge const *edge = pathfinding->edges + blocking_edge;
			if (edge->flags_and_surface_index[1] & k_smash_passable_edge_high_flag)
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

/* Forced inline to match the original's code. It returns NULL at the end or while AI is inactive. */
PRIVATE __forceinline s_clump *clump_datum_walk_next(s_clump_datum_walk *iterator)
{
	s_clump *clump = NULL;

	if (g_ai_shared_state->active)
	{
		s_record_pool *pool = iterator->iterator.data;
		long index = data_next_absolute_index_inlined(pool, iterator->iterator.index + 1);
		byte *datum;

		if (index != NONE)
		{
			datum = pool->data + pool->size * index;
			iterator->iterator.index = index;
			iterator->iterator.datum_index = (*(short *)datum << k_record_pool_salt_shift) | index;
		}
		else
		{
			iterator->iterator.index = pool->maximum_count;
			iterator->iterator.datum_index = NONE;
			datum = 0;
		}
		iterator->iterator.datum = datum;
		if (datum)
			clump = (s_clump *)datum;
		iterator->clump_index = iterator->iterator.datum_index;
	}
	return clump;
}

// Counts enemies inside enemy_radius and checks for nonhostile units inside the larger radius, including
// the actor itself. Only clumps centered less than 6 units beyond that range qualify. If team 1 is not
// an enemy, any player unit inside the larger radius also counts as a friend.
// @retail 0x255d60
bool actor_has_friend_near_point(
	long actor_index, point3f const *point, real enemy_radius, real friend_radius, short *enemy_count)
{
	real friend_range = enemy_radius > friend_radius ? enemy_radius : friend_radius;
	s_actor_view *actor = actor_get(actor_index);
	bool is_friend_near = false;
	long enemies_near = 0;
	real friend_range_squared = friend_range * friend_range;
	real enemy_radius_squared = enemy_radius * enemy_radius;

	// Only visit members of clumps whose outer radius reaches the danger area.
	s_clump_datum_walk clump_walk;
	clump_datum_walk_new(&clump_walk);
	for (;;)
	{
		s_clump *clump = clump_datum_walk_next(&clump_walk);
		if (!clump)
		{
			break;
		}
		bool is_hostile = game_is_team_hostile(actor->team, clump->team);
		vector3f clump_offset;
		vector3d_from_points3d(&clump->center, point, &clump_offset);
		if (sqrt(length_sq3f(&clump_offset)) < friend_range + k_clump_outer_radius)
		{
			s_clump_member_iterator member_iterator;
			s_actor_view *member;
			member_iterator.next_index = clump->first_actor_index;
			member_iterator.index = NONE;

			// A single friend settles this clump. Other clumps may still add enemies.
			while ((member = clump_next_member(&member_iterator)) != NULL)
			{
				if (member->unit_index != NONE)
				{
					point3f member_position;
					vector3f member_offset;
					object_get_world_position(member->unit_index, &member_position);
					vector3d_from_points3d(point, &member_position, &member_offset);
					real distance_squared = length_sq3f(&member_offset);
					// Friends get at least as much clearance as enemies.
					if (is_hostile)
					{
						if (enemy_radius_squared > distance_squared)
						{
							enemies_near++;
						}
					}
					else if (friend_range_squared > distance_squared)
					{
						is_friend_near = true;
						break;
					}
				}
			}
		}
	}

	// Players outside the clumps can still be in danger.
	if (!is_friend_near && !team_is_enemy(actor->team, k_ai_player_team))
	{
		s_record_pool_iterator player_iterator;
		player_iterator.data = g_player_records;
		player_iterator.index = NONE;
		for (;;)
		{
			s_player_datum *player = (s_player_datum *)data_iterator_next_calling(&player_iterator);
			if (!player)
			{
				break;
			}
			long player_unit_index = player->unit_index;
			if (player_unit_index != NONE)
			{
				vector3f player_offset;
				vector3d_from_points3d(point, &object_get(player_unit_index)->bounds_center, &player_offset);
				if (friend_range_squared > length_sq3f(&player_offset))
				{
					is_friend_near = true;
					break;
				}
			}
		}
	}
	if (enemy_count)
	{
		*enemy_count = (short)enemies_near;
	}
	return is_friend_near;
}

// Plan a throw only if the actor has a clump and a throw animation and the blast area is safe.
// @retail 0x255b10
bool actor_plan_grenade_throw(
	long actor_index, s_path_node_position const *target_point, long prop_ref_index, bool tracks_target)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	long target_vehicle_index = NONE;
	point3f world_point;
	if (target_point->output_index == NONE ||
		!path_node_point_to_world(target_point->output_index, &target_point->point, &world_point))
	{
		world_point = target_point->point;
	}

	// Require either a throw overlay for the stored animation state or a throw action.
	long thrower_unit_index = actor->unit_index;
	s_object_common_datum *unit = (s_object_common_datum *)object_get(thrower_unit_index);
	s_animation_state *animation = (s_animation_state *)((byte *)unit + unit->animation_state_offset);
	long animation_mode = animation->stored_names.mode;
	if (animation_mode == NONE)
	{
		animation_mode = _animation_mode_default;
	}
	c_animation_in_graph throw_animation =
		((s_graph_tag *)g_tag_instances[animation->graph_tag_index & 0xffff].bytes)->overlay_get(
			animation_mode, animation->stored_names.weapon_class, animation->stored_names.weapon_type,
			_animation_throw_grenade, NULL, NULL, NULL);
	if ((throw_animation.index != NONE ||
		unit_animation_has_action(thrower_unit_index, _string_id_current, _animation_throw_grenade)) &&
		actor->clump_index != NONE)
	{
		// A point directly to either side qualifies. Reject points behind or at the same horizontal position.
		point2f direction;
		direction.x = world_point.x - actor->position.x;
		direction.y = world_point.y - actor->position.y;
		if (normalize2d(&direction) > 0.f &&
			actor->forward.i * direction.x + actor->forward.j * direction.y >= 0.f)
		{
			s_character_grenade_settings *grenade_settings =
				(s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);
			if (grenade_settings &&
				actor_is_grenade_target_valid(actor_index, prop_ref_index, &world_point, &target_vehicle_index))
			{
				short enemy_count;
				if (!actor_has_friend_near_point(actor_index, &world_point, grenade_settings->enemy_radius,
					grenade_settings->friend_radius, &enemy_count) &&
					actor_prepare_grenade_throw(target_point, actor_index, prop_ref_index, target_vehicle_index, tracks_target))
				{
					result = true;
				}
			}
		}
	}
	return result;
}

// Recheck the saved throw before requesting it. A successful plan renews the one-second attempt timer.
// @retail 0x255ce0
bool actor_refresh_grenade_throw(long actor_index)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	s_object_common_datum *unit = (s_object_common_datum *)object_get(actor->unit_index);
	if (!unit_animation_blocks_new_action(actor->unit_index) && unit->recent_body_damage == 0.f)
	{
		result = actor_plan_grenade_throw(actor_index, &actor->planned_destination,
			actor->grenade_target_prop_ref_index, actor->tracks_target);
	}
	return result;
}

short __stdcall actor_behavior_smash_obstacle_trigger(long actor_index, s_slot *slot);

s_slot_handler_0 g_actor_behavior_smash_obstacle =
{
	_behavior_smash_obstacle, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_smash_obstacle_trigger
};

// Time a blow against the blocking object without interrupting the movement behavior.
// @retail 0x255740
short __stdcall actor_behavior_smash_obstacle_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->blocking_object_index != NONE && actor->obstacle_action == _obstacle_action_smash)
	{
		long unit_index = actor->unit_index;
		if (!unit_animation_blocks_new_action(unit_index) && actor->is_moving)
		{
			long obstacle_index = actor->blocking_object_index;
			s_slot_object_view *obstacle = object_get(obstacle_index);

			// Compare the path with the facing in the horizontal plane.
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
									((s_biped_definition *)g_tag_instances[unit->tag_index & 0xffff].bytes)->biped.physics.radius;
							forward_distance -= obstacle->bounds_radius;
							if (dot3f(&facing, &path_heading) > k_smash_facing_cosine)
							{
								// Prefer shoving to the obstacle's side if clear. Otherwise compare reaches adjusted
								// for its offset when either exceeds k_smash_minimum_side_reach, favoring right on ties; else ahead.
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
