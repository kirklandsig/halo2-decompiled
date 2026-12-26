// @flags /O2 /arch:SSE /Gr
/* The behavior of an actor that carries a deployable weapon (0x82): it goes to a firing position marked for
   this, or to a point given by its command script, sets the weapon up there and takes the seat that controls
   it. */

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
#include "vocalization_selection.h"
#include "path.h"
#include "ai.h"
#include "units.h"
#include "unit_animation_control.h"
#include "command_scripts.h"

enum
{
	k_deployment_point_set_flag = 2,
	k_deployment_exclusion_count = 4
};

#define k_deployment_maximum_range 25.0f
#define k_deployment_invalid_cost k_real_max
#define k_deployment_unreachable_distance 3.4028235e38f
#define k_deployment_facing_threshold 0.9f
#define k_deployment_base_cost_scale 2.0f

// Repeat the declaration so the original compiler inlines the lookup here.
__forceinline s_scenario_script_point *scenario_script_point_get(long reference);

// Only the automatic search skips points the actor could not reach.
struct s_weapon_deployment_state
{
	bool was_deployment_accepted;
	byte unknown01[3];
	long deployed_weapon_index;
	point3f facing;
	bool has_facing;
	bool has_script_point;
	byte unknown16[2];
	long script_point_reference;
	long excluded_positions[k_deployment_exclusion_count];
	short excluded_count;
	byte unknown2e[0x34 - 0x2e];
};

// The command script supplies its point in this slot before the behavior starts.
struct s_slot_82
{
	s_slot_header header;
	s_weapon_deployment_state deployment;
};

CHECK_SIZE(s_slot_82, sizeof(s_slot));
CHECK_OFFSET(s_slot_82, deployment.deployed_weapon_index, 0x10);
CHECK_OFFSET(s_slot_82, deployment.excluded_positions, 0x28);
CHECK_OFFSET(s_slot_82, deployment.excluded_count, 0x38);

real g_actor_behavior_deploy_max_range = k_deployment_maximum_range;

/* The world position of a point target. A point with an output index is relative to a moving object; if it
   cannot be converted, it is used as it is. */
PRIVATE inline void actor_point_target_position(s_actor_point_target const *target, point3f *position)
{
	if (target->output_index == NONE || !path_node_point_to_world(target->output_index, &target->point, position))
	{
		*position = target->point;
	}
}

// Favor nearby points that face the target. A point facing
// directly at the target costs the walk plus the range to the target.
// @retail 0x1c0b80
bool actor_choose_deployment_position(long actor_index, long const *excluded_positions, short excluded_count,
	s_actor_point_target *destination_out, long *sector_index_out, long *reference_out)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (actor->prop_ref_index != NONE)
	{
		s_scenario_scripting_view *scenario = (s_scenario_scripting_view *)g_scenario;
		point3f *target_position = &prop_node_state(prop_node_get(actor->prop_ref_index))->position;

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
						long position_reference = (point_set_index << 16) | (word)point_index;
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
						if (position_target->output_index == NONE)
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
							if (position_target->output_index == NONE)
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
							if (position_target->output_index == NONE)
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
void actor_deployment_set_script_point(s_slot_82 *state, long reference)
{
	if (command_script_point_is_valid(reference))
	{
		state->deployment.has_script_point = true;
		state->deployment.script_point_reference = reference;
	}
}

// Automatic deployment needs a target and yields to close approach. A script can request deployment directly.
// @retail 0x1c10a0
short __stdcall actor_behavior_deploy_weapon_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;

	if (actor->has_deployable_weapon && !actor->is_close_approach_enabled && actor->prop_ref_index != NONE)
	{
		result = k_actor_priority_high;
	}
	return result;
}

// Resets movement and clears the deployed object, facing and list of rejected positions.
// @retail 0x1c10f0
bool __stdcall actor_behavior_deploy_weapon_start(long actor_index, s_slot *slot)
{
	s_slot_82 *state = (s_slot_82 *)slot_state_get(slot);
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

// Plant the weapon when facing the right way. Once the actor is free to act
// again, try the first gunner seat and finish even if someone occupies it.
// @retail 0x1c1160
short __stdcall actor_behavior_deploy_weapon_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_continue;
	s_weapon_deployment_state *state = (s_weapon_deployment_state *)slot->local_variables;

	if (actor_get(actor_index)->route_status == k_route_arrived)
	{
		s_actor_view *actor = actor_get(actor_index);
		long unit_index;

		// Wait for a free animation and the requested facing before planting.
		// The original compiler keeps the test in a local. The deployment callback clears has_deployable_weapon.
		if (bool carries_weapon = actor->has_deployable_weapon)
		{
			unit_index = actor->unit_index;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				real alignment = 1.0f;

				if (state->has_facing)
				{
					alignment = dot3f((vector3f *)&state->facing, &actor->forward);
				}
				if (alignment > k_deployment_facing_threshold)
				{
					s_unit_request request;

					request.type = _unit_request_plant_weapon;
					request.weapon_deployment.has_vector = state->has_facing;
					if (state->has_facing)
					{
						request.weapon_deployment.vector = *(vector3f *)&state->facing;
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
				long vehicle_index = state->deployed_weapon_index;

				result = g_actor_behavior_result_none;
				if (vehicle_index != NONE)
				{
					s_unit_definition *tag =
						(s_unit_definition *)g_tag_instances[object_get(vehicle_index)->tag_index & 0xffff].bytes;
					short seat_index;

					// Only the first seat that controls the weapon is eligible.
					for (seat_index = 0; seat_index < tag->unit.seats.count; seat_index++)
					{
						s_unit_seat_definition *seat =
							&((s_unit_seat_definition *)tag->unit.seats.address)[seat_index];

						if (TEST_FIELD_BIT(seat->flags.controls_weapon))
						{
							if (seat_index != NONE && unit_seat_find_seated_child(vehicle_index, seat_index) == NONE)
							{
								long entering_unit_index = actor->unit_index;
								s_unit_request action;

								action.vehicle_entry.object_index = vehicle_index;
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

// Tries the script point or searches for a firing position. Only the search skips previously failed
// goals, so a script point can be retried. No position or a fifth failed goal ends the behavior.
// @retail 0x1c1320
bool __stdcall actor_behavior_deploy_weapon_move(long actor_index, s_slot *slot)
{
	bool result = true;

	if (actor_get(actor_index)->can_update_path &&
		!(actor_get(actor_index)->has_valid_path && actor_get(actor_index)->route_status == k_route_following) &&
		actor_get(actor_index)->route_status != k_route_arrived)
	{
		s_weapon_deployment_state *state = (s_weapon_deployment_state *)slot->local_variables;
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

		// Save the point's facing only after accepting the route.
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

// Turns the actor to face the chosen direction once it reaches the firing position.
// @retail 0x1c14b0
void __stdcall actor_behavior_deploy_weapon_control(long actor_index, s_slot *slot)
{
	s_slot_82 *state = (s_slot_82 *)slot;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->route_status == k_route_arrived && state->deployment.has_facing)
	{
		actor->aiming_mode = _actor_aim_to_fire;
		actor->aiming_direction_type = _actor_direction_vector;
		actor->aiming_target.point = state->deployment.facing;
		actor->requests_precise_facing = true;
	}
}

// Clears a matching index at slot +0x10, such as a deployed weapon or an ally to collect.
// @retail 0x1c1520
void __stdcall actor_behavior_clear_matching_slot_index(long actor_index, s_slot *slot, long index)
{
	s_slot_82 *state = (s_slot_82 *)slot;

	if (state->deployment.deployed_weapon_index == index)
	{
		state->deployment.deployed_weapon_index = NONE;
	}
}

s_slot_handler_2 g_actor_behavior_deploy_weapon =
{
	{
		_behavior_deploy_weapon, _slot_with_callbacks, k_behavior_alert_states, k_initial_decision_stamp, 0,
		actor_behavior_deploy_weapon_priority, actor_behavior_deploy_weapon_evaluate,
		actor_behavior_deploy_weapon_start, 0, NONE, {0},
		0, 0, actor_behavior_clear_matching_slot_index, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_deploy_weapon_move, slot_proc_nothing, actor_behavior_deploy_weapon_control
};
