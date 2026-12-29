// @flags /O2 /arch:SSE /Gr
/* An actor carrying a deployable weapon goes to a marked deployment point or one given by its command
   script, sets up the weapon and tries to take the gunner seat. Start at actor_behavior_deploy_weapon_move
   for the choice of position and actor_behavior_deploy_weapon_evaluate for deployment on arrival.
   Other behaviors also use actor_behavior_clear_matching_slot_index to forget a removed actor,
   object or target reference. */

#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "actor_shared_records.h"
#include "normalize3d.h"
#include <math.h>
#include "actor_behavior.h"
#include "actor_behavior_deploy_weapon.h"
#include "actor_path_movement.h"
#include "object_script_values.h"
#include "object_tag_definitions.h"
#include "path_node_bindings.h"
#include "path.h"
#include "ai.h"
#include "units.h"
#include "unit_animation_control.h"
#include "command_scripts.h"

enum
{
	k_deployment_point_set_flag = 2
};

#define k_deployment_maximum_range 25.0f
#define k_deployment_invalid_cost k_real_max
#define k_deployment_unreachable_distance 3.4028235e38f // What path_estimate_distance gives for a point out of reach.
#define k_deployment_facing_threshold 0.9f
#define k_deployment_base_cost_scale 2.0f

// The second declaration forces the lookup inline here to match the original's code.
__forceinline s_scenario_script_point *scenario_script_point_get(long reference);

real g_actor_behavior_deploy_max_range = k_deployment_maximum_range;

/* Write the world position of a deployment point. Here target is the place to go, not the enemy.
   A binding_index other than NONE means the point uses the coordinates of a node on a moving object.
   If conversion fails, copy the stored coordinates unchanged. */
PRIVATE inline void actor_point_target_position(s_actor_point_target const *target, point3f *position)
{
	if (target->binding_index == NONE || !path_node_point_to_world(target->binding_index, &target->point, position))
	{
		*position = target->point;
	}
}

// Choose a reachable deployment point and return true if its position, sector and reference are written.
// The point must be in the loaded section with the target in front of it.
// Score the walk plus the range to the target, with a penalty for facing away from a direct shot.
// The lowest score wins. excluded_positions lists the points to skip, as references of the kind
// that reference_out receives.
// @retail 0x1c0b80
bool actor_choose_deployment_position(long actor_index, long const *excluded_positions, short excluded_count,
	s_actor_point_target *destination_out, long *sector_index_out, long *reference_out)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_loaded_scenario *scenario = g_scenario;
		point3f *target_position = &prop_node_observation(prop_node_get(actor->current_target_prop_ref_index))->position;

		if (scenario->scripting_data_count > 0)
		{
			s_scenario_scripting_data *scripting_data = scenario->scripting_data;
			real best_cost = k_deployment_invalid_cost;
			s_path_source source;
			s_path_settings settings;
			byte *buffer;
			short point_set_index;

			// Run one bounded path search for all candidate points.
			actor_initialize_path_source(actor_index, &source);
			source.distance_limit_valid = true;
			source.distance_limit = g_actor_behavior_deploy_max_range;
			actor_build_path_settings(actor_index, &settings);
			buffer = ai_scratch_buffer_get();
			path_search_initialize((s_path_search_state *)buffer, NULL, &settings, &source, 0);
			path_search_run(buffer);

			// Only deployment sets in the loaded section can supply a point.
			for (point_set_index = 0; point_set_index < scripting_data->point_set_count; point_set_index++)
			{
				s_scenario_point_set *point_set = &scripting_data->point_sets[point_set_index];

				if ((point_set->flags & k_deployment_point_set_flag) && point_set->bsp_index == g_scenario_loaded_structure)
				{
					short point_index;

					for (point_index = 0; point_index < point_set->point_count; point_index++)
					{
						long position_reference = (point_set_index << (long)k_high_word_shift) | (word)point_index;
						s_scenario_script_point *script_point;
						s_actor_point_target const *position_target;
						point3f point;
						vector3f offset;
						real path_distance;
						short i;

						// Skip rejected points before converting their positions to world space.
						for (i = 0; i < excluded_count; i++)
						{
							if (excluded_positions[i] == position_reference)
							{
								goto next_position;
							}
						}

						// Discard points beyond walking range even in a straight line.
						script_point = &point_set->points[point_index];
						position_target = &script_point->position;
						real range_squared;
						if (position_target->binding_index == NONE)
						{
							vector3d_from_points3d(&position_target->point, &actor->position, &offset);
							range_squared = length_sq3f(&offset);
						}
						else
						{
							actor_point_target_position(position_target, &point);
							vector3d_from_points3d(&point, &actor->position, &offset);
							range_squared = length_sq3f(&offset);
						}
						if (!(range_squared < g_actor_behavior_deploy_max_range * g_actor_behavior_deploy_max_range))
						{
							continue;
						}

						// For reachable points, add the distance from the weapon to the target.
						path_estimate_distance(buffer, script_point->sector_index, position_target, &path_distance, 0, 0);
						if (k_deployment_unreachable_distance > path_distance)
						{
							real total_distance;
							real cost;
							vector3f target_to_point;
							point3f cost_point;
							point3f direction_point;

							real target_distance_squared;
							if (position_target->binding_index == NONE)
							{
								vector3d_from_points3d(&position_target->point, target_position, &offset);
								target_distance_squared = length_sq3f(&offset);
							}
							else
							{
								actor_point_target_position(position_target, &cost_point);
								vector3d_from_points3d(&cost_point, target_position, &offset);
								target_distance_squared = length_sq3f(&offset);
							}

							// Penalize oblique shots and reject points facing away from the target.
							total_distance = (real)sqrt(target_distance_squared) + path_distance;
							if (position_target->binding_index == NONE)
								vector3d_from_points3d(target_position, &position_target->point, &target_to_point);
							else
							{
								actor_point_target_position(position_target, &direction_point);
								vector3d_from_points3d(target_position, &direction_point, &target_to_point);
							}
							if (normalize3d(&target_to_point) > 0.0f)
							{
								vector3f facing;
								real alignment;

								facing.i = (real)cos(script_point->facing);
								facing.j = (real)sin(script_point->facing);
								facing.k = 0.0f;
								alignment = -dot3f(&target_to_point, &facing);
								if (alignment > 0.0f)
								{
									cost = (k_deployment_base_cost_scale - alignment) * total_distance;
								}
								else
								{
									cost = k_deployment_invalid_cost;
								}
							}
							else
							{
								cost = k_deployment_invalid_cost;
							}

							// Save the point in its original coordinate space for the movement goal.
							if (best_cost > cost)
							{
								*destination_out = script_point->position;
								*sector_index_out = script_point->sector_index;
								best_cost = cost;
								*reference_out = position_reference;
								result = true;
							}
						}
					next_position:;
					}
				}
			}
			ai_scratch_buffer_release(buffer);
		}
	}
	return result;
}

// Saves a valid point from the command script as the requested deployment position.
// @retail 0x1c1080
void actor_deployment_set_script_point(s_deploy_weapon_slot_state *state, long reference)
{
	if (command_script_point_is_valid(reference))
	{
		state->deployment.has_script_point = true;
		state->deployment.script_point_reference = reference;
	}
}

// Give automatic deployment high priority if the actor carries a deployable weapon,
// has a target and has close approach disabled. Otherwise give it zero priority.
// Close approach is a setting that lets the actor move in on its target.
// A script can request deployment directly.
// @retail 0x1c10a0
short __stdcall actor_behavior_deploy_weapon_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;

	if (actor->has_deployable_weapon && !actor->is_close_approach_enabled && actor->current_target_prop_ref_index != NONE)
	{
		result = k_actor_priority_high;
	}
	return result;
}

// Initialize deployment and always return true. Reset movement and clear the deployed
// object, facing and list of rejected positions. Keep any point supplied by the script.
// @retail 0x1c10f0
bool __stdcall actor_behavior_deploy_weapon_start(long actor_index, s_slot *slot)
{
	s_deploy_weapon_slot_state *state = (s_deploy_weapon_slot_state *)slot_state_get(slot);
	s_actor_view *actor = actor_get(actor_index);
	// Keep the second lookup and the split stores for the original compiler.
	s_actor_view *movement_actor = actor_get(actor_index);
	actor->has_valid_path = false;
	actor->blocking_object_index = NONE;
	actor->obstacle_action = NONE;
	movement_actor->path_exclusion_mask = 0;
	movement_actor->saved_link_count = 0;
	movement_actor->goal_type = _goal_none;
	movement_actor->route_status = k_route_none;
	state->deployment.was_deployment_accepted = false;
	state->deployment.deployed_weapon_index = NONE;
	state->deployment.excluded_count = 0;
	state->deployment.has_facing = false;
	return true;
}

// Requests deployment on arrival. Returns continue until the actor no longer carries the weapon and is free to act
// again, then NONE. The actor must have the required facing before the unit is asked to plant the weapon.
// It tries the first gunner seat and finishes even if someone occupies it.
// @retail 0x1c1160
short __stdcall actor_behavior_deploy_weapon_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	short result = g_actor_behavior_result_continue;
	s_weapon_deployment_state *state = &((s_deploy_weapon_slot_state *)slot)->deployment;

	if (actor_get(actor_index)->route_status == k_route_arrived)
	{
		s_actor_view *actor = actor_get(actor_index);
		long unit_index;

		// The deployment callback clears has_deployable_weapon.
		// The test uses a local to match the original's code.
		if (bool carries_weapon = actor->has_deployable_weapon)
		{
			unit_index = actor->unit_index;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				real alignment = 1.0f;

				if (state->has_facing)
				{
					// The saved point holds the direction the weapon should face.
					alignment = dot3f((vector3f *)&state->facing, &actor->forward);
				}
				if (alignment > k_deployment_facing_threshold)
				{
					s_unit_request request;

					request.type = _unit_request_plant_weapon;
					request.weapon_deployment.has_facing = state->has_facing;
					if (state->has_facing)
					{
						request.weapon_deployment.facing.xyz = state->facing;
					}
					state->was_deployment_accepted = unit_request_dispatch(actor->unit_index, &request);
				}
			}
		}
		else
		{
			unit_index = actor->unit_index;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				// actor_behavior_record_deployed_weapon stores the placed weapon here.
				// The actor can request entry into the weapon's gunner seat as it does for a vehicle.
				long deployed_weapon_index = state->deployed_weapon_index;

				result = g_actor_behavior_result_none;
				if (deployed_weapon_index != NONE)
				{
					s_unit_definition *tag =
						(s_unit_definition *)g_tag_instances[object_get(deployed_weapon_index)->tag_index & k_tag_index_mask].bytes;
					short seat_index;

					// Only the first seat that controls the weapon is eligible.
					for (seat_index = 0; seat_index < tag->unit.seats.count; seat_index++)
					{
						s_unit_seat_definition *seat =
							&((s_unit_seat_definition *)tag->unit.seats.address)[seat_index];

						if (TEST_FIELD_BIT(seat->flags.controls_weapon))
						{
							if (seat_index != NONE && unit_seat_find_seated_child(deployed_weapon_index, seat_index) == NONE)
							{
								long entering_unit_index = actor->unit_index;
								s_unit_request action;

								action.vehicle_entry.object_index = deployed_weapon_index;
								action.type = _unit_request_vehicle_entry;
								action.vehicle_entry.seat_index = seat_index;
								action.vehicle_entry.skips_entry_animation = false;
								action.vehicle_entry.forces_seat_entry = false;
								unit_request_dispatch(entering_unit_index, &action);
							}
							break;
						}
					}
				}
			}
		}
	}
	return result;
}

// Try to reach the script point or a chosen deployment point and return true while
// the behavior can continue. Only the search skips previously failed goals,
// so a script point can be retried. The first four failed goals allow another try.
// No position or a fifth failed goal ends the behavior.
// @retail 0x1c1320
bool __stdcall actor_behavior_deploy_weapon_move(long actor_index, s_slot *slot)
{
	bool result = true;

	if (actor_get(actor_index)->can_update_path &&
		!(actor_get(actor_index)->has_valid_path && actor_get(actor_index)->route_status == k_route_following) &&
		actor_get(actor_index)->route_status != k_route_arrived)
	{
		s_weapon_deployment_state *state = &((s_deploy_weapon_slot_state *)slot)->deployment;
		s_actor_point_target target;
		long sector_index = NONE;
		long position_reference = NONE;

		// A script can insist on the same point after a failed approach.
		if (state->has_script_point)
		{
			s_scenario_script_point *script_point;

			position_reference = state->script_point_reference;
			script_point = scenario_script_point_get(position_reference);
			target = script_point->position;
			sector_index = script_point->sector_index;
		}
		else
		{
			actor_choose_deployment_position(actor_index, state->excluded_positions, state->excluded_count,
				&target, &sector_index, &position_reference);
		}
		if (position_reference == NONE)
		{
			result = false;
			goto done;
		}

		// Save the point's facing only after accepting the movement goal.
		if (actor_set_point_goal(actor_index, &target, sector_index, NONE, false))
		{
			s_scenario_script_point *script_point = scenario_script_point_get(position_reference);

			state->facing.x = (real)cos(script_point->facing);
			state->facing.y = (real)sin(script_point->facing);
			state->facing.z = 0.0f;
			state->has_facing = true;
			result = true;
			goto done;
		}

		// Limit retries even when the script supplies the point.
		if (state->excluded_count < (long)NUMBEROF(state->excluded_positions))
		{
			state->excluded_positions[state->excluded_count++] = position_reference;
		}
		else
		{
			result = false;
		}
	}
done:
	return result;
}

// Turns the actor to the facing of the deployment point once it arrives there.
// @retail 0x1c14b0
void __stdcall actor_behavior_deploy_weapon_control(long actor_index, s_slot *slot)
{
	s_deploy_weapon_slot_state *state = (s_deploy_weapon_slot_state *)slot;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->route_status == k_route_arrived && state->deployment.has_facing)
	{
		actor->aiming_mode = _actor_aim_to_fire;
		actor->aiming_direction_type = _actor_direction_vector;
		actor->aiming_target.point = state->deployment.facing;
		actor->requests_precise_facing = true;
	}
}

// Forgets an actor, prop reference or object that was removed. Sets the saved index to NONE if it matches.
// Several behaviors share this callback because each keeps its index at slot offset 0x10.
// deployed_weapon_index can therefore stand for another index here, such as an ally to collect.
// @retail 0x1c1520
void __stdcall actor_behavior_clear_matching_slot_index(long actor_index, s_slot *slot, long index)
{
	s_deploy_weapon_slot_state *state = (s_deploy_weapon_slot_state *)slot;

	if (state->deployment.deployed_weapon_index == index)
	{
		state->deployment.deployed_weapon_index = NONE;
	}
}

s_slot_action_handler g_actor_behavior_deploy_weapon =
{
	{
		_behavior_deploy_weapon, _slot_action, k_behavior_alert_states, k_initial_decision_stamp, 0,
		actor_behavior_deploy_weapon_priority, actor_behavior_deploy_weapon_evaluate,
		actor_behavior_deploy_weapon_start, 0, NONE, {0},
		0, 0, actor_behavior_clear_matching_slot_index, 0, 0, 0, 0
	},
	actor_behavior_deploy_weapon_move, slot_proc_nothing, actor_behavior_deploy_weapon_control
};
