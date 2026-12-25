// @flags /O2 /arch:SSE /Gr
/* The behavior of an actor that carries a deployable weapon (0x82): it goes to a firing position marked for
   this, or to a point given by its command script, sets the weapon up there and takes the seat that controls
   it. */

#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_shared_records.h"
#include "normalize3d.h"
#include <math.h>
#include "actor_behavior_deploy_weapon.h"
#include "vocalization_selection.h"
#include "path.h"
#include "ai.h"
#include "units.h"
#include "unit_animation_control.h"
#include "command_scripts.h"

__forceinline s_scenario_script_point *scenario_script_point_get(long reference);

struct s_slot_82
{
	s_slot_header header;
	bool was_deployment_accepted;
	byte unknown0d[3];
	long deployed_weapon_index;
	point3f facing;
	bool has_facing;
	bool has_script_point;
	byte unknown22[2];
	long script_point_reference;
	long unknown28[4];
	short excluded_count;
	byte unknown3a[0x40 - 0x3a];
};

/* The same state without the header. The excluded positions are those the actor could not reach. */
struct s_slot_82_data
{
	bool was_deployment_accepted;
	byte unknown01[3];
	long deployed_weapon_index;
	point3f facing;
	bool has_facing;
	bool has_script_point;
	byte unknown16[2];
	long script_point_reference;
	long excluded_positions[4];
	short excluded_count;
	byte unknown2e[0x34 - 0x2e];
};

/* The part of a prop's state used here. */
struct s_prop_state_point
{
	long unknown00;
	point3f position;
};

/* A seat of the deployed weapon (0xb0 bytes), and the part of the weapon's tag that lists the seats. */
struct s_vehicle_seat_view
{
	struct
	{
		dword unknown0 : 3;
		dword controls_weapon : 1;
		dword unknown4 : 28;
	} flags;
	byte unknown04[0xb0 - 0x4];
};

struct s_vehicle_tag_view
{
	byte unknown000[0x1c8];
	long seat_count;
	s_vehicle_seat_view *seats;
};

/* The farthest a firing position may be from the actor. */
real g_actor_behavior_deploy_max_range = 25.0f;

/* The world position of a point target. A point with an output index is relative to a moving object; if it
   cannot be converted, it is used as it is. */
PRIVATE inline void actor_point_target_position(s_actor_point_target const *target, point3f *position)
{
	if (target->output_index == NONE || !path_node_point_to_world(target->output_index, &target->point, position))
	{
		*position = target->point;
	}
}

// Searches reachable script points in sets with flag 2 in the loaded structure.
// The target must be in front of the position. The cost is the sum of path length and target distance
// multiplied by two minus the cosine of the facing angle.
// @retail 0x1c0b80
bool actor_choose_deployment_position(long actor_index, long const *excluded, short excluded_count,
	s_actor_point_target *target, long *sector_index_out, long *reference)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (actor->prop_ref_index != NONE)
	{
		s_scenario_scripting_view *scenario = (s_scenario_scripting_view *)g_scenario;
		point3f *prop_position = &((s_prop_state_point *)prop_node_state(prop_node_get(actor->prop_ref_index)))->position;

		if (scenario->scripting_data_count > 0)
		{
			s_scenario_scripting_data *scripting_data = scenario->scripting_data;
			real best_cost = 3.4028235e38f;
			s_path_source source;
			s_path_settings settings;
			byte *buffer;
			short point_set_index;

			actor_initialize_path_source(actor_index, &source);
			source.distance_limit_valid = true;
			source.distance_limit = g_actor_behavior_deploy_max_range;
			actor_build_path_settings(actor_index, &settings);
			buffer = ai_scratch_buffer_get();
			path_search_initialize((s_path_search_state *)buffer, NULL, &settings, &source, 0);
			path_search_run(buffer);
			for (point_set_index = 0; point_set_index < scripting_data->point_set_count; point_set_index++)
			{
				s_scenario_point_set *point_set = &scripting_data->point_sets[point_set_index];

				if ((point_set->flags & 2) && point_set->bsp_index == g_scenario_loaded_structure)
				{
					short point_index;

					for (point_index = 0; point_index < point_set->point_count; point_index++)
					{
						long position_reference = (point_set_index << 16) | (word)point_index;
						s_scenario_script_point *script_point;
						s_actor_point_target const *position_target;
						point3f point;
						vector3f vector;
						real path_distance;
						short i;

						for (i = 0; i < excluded_count; i++)
						{
							if (excluded[i] == position_reference)
							{
								goto next_position;
							}
						}
						script_point = &point_set->points[point_index];
						position_target = &script_point->position;
						real range_squared;
						if (position_target->output_index == NONE)
						{
							vector3d_from_points3d(&position_target->point, &actor->position, &vector);
							range_squared = length_sq3f(&vector);
						}
						else
						{
							actor_point_target_position(position_target, &point);
							vector3d_from_points3d(&point, &actor->position, &vector);
							range_squared = length_sq3f(&vector);
						}
						if (!(range_squared < g_actor_behavior_deploy_max_range * g_actor_behavior_deploy_max_range))
						{
							continue;
						}
						path_estimate_distance(buffer, script_point->sector_index, position_target, &path_distance, 0, 0);
						if (3.4028235e38f > path_distance)
						{
							real distance;
							real cost;
							vector3f direction;
							point3f cost_point, direction_point;

							real length_squared;
							if (position_target->output_index == NONE)
							{
								vector3d_from_points3d(&position_target->point, prop_position, &vector);
								length_squared = length_sq3f(&vector);
							}
							else
							{
								actor_point_target_position(position_target, &cost_point);
								vector3d_from_points3d(&cost_point, prop_position, &vector);
								length_squared = length_sq3f(&vector);
							}
							distance = (real)sqrt(length_squared) + path_distance;
							if (position_target->output_index == NONE)
								vector3d_from_points3d(prop_position, &position_target->point, &direction);
							else
							{
								actor_point_target_position(position_target, &direction_point);
								vector3d_from_points3d(prop_position, &direction_point, &direction);
							}
							if (normalize3d(&direction) > 0.0f)
							{
								vector3f facing;
								real alignment;

								facing.i = (real)cos(script_point->facing);
								facing.j = (real)sin(script_point->facing);
								facing.k = 0.0f;
								alignment = -dot3f(&direction, &facing);
								if (alignment > 0.0f)
								{
									cost = (2.0f - alignment) * distance;
								}
								else
								{
									cost = 3.4028235e38f;
								}
							}
							else
							{
								cost = 3.4028235e38f;
							}
							if (best_cost > cost)
							{
								*target = script_point->position;
								*sector_index_out = script_point->sector_index;
								best_cost = cost;
								*reference = position_reference;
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
		state->has_script_point = true;
		state->script_point_reference = reference;
	}
}

// Returns priority three when the actor has a deployable weapon and a target and is not in a close approach.
// @retail 0x1c10a0
short __stdcall actor_behavior_deploy_weapon_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->has_deployable_weapon && !actor->is_close_approach_enabled && actor->prop_ref_index != NONE)
	{
		result = 3;
	}
	return result;
}

// Resets movement and clears the deployed object, facing and list of rejected positions.
// @retail 0x1c10f0
bool __stdcall actor_behavior_deploy_weapon_start(long actor_index, s_slot *slot)
{
	s_slot_82 *state = (s_slot_82 *)slot_state_get(slot);
	s_actor_view *actor = actor_get(actor_index);
	s_actor_view *movement_actor = actor_get(actor_index);
	actor->has_valid_path = false;
	actor->blocking_object_index = NONE;
	actor->obstacle_action = NONE;
	movement_actor->path_exclusion_mask = 0;
	movement_actor->saved_link_count = 0;
	movement_actor->goal_type = 0;
	movement_actor->route_status = 0;
	state->was_deployment_accepted = false;
	state->deployed_weapon_index = NONE;
	state->excluded_count = 0;
	state->has_facing = false;
	return true;
}

// On arrival, requests deployment (0x35) if no facing is set or the facing cosine exceeds 0.9.
// Once the actor no longer carries the weapon and can act, the behavior ends. It requests entry (0x1c)
// only if the first seat that controls the deployed weapon is empty.
// @retail 0x1c1160
short __stdcall actor_behavior_deploy_weapon_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_continue;
	s_slot_82_data *state = (s_slot_82_data *)slot->local_variables;

	if (actor_get(actor_index)->route_status == 2)
	{
		s_actor_view *actor = actor_get(actor_index);
		long unit_index;

		if (bool vector_request = actor->has_deployable_weapon)
		{
			unit_index = actor->unit_index;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				real alignment = 1.0f;

				if (state->has_facing)
				{
					alignment = dot3f((vector3f *)&state->facing, &actor->forward);
				}
				if (alignment > 0.9f)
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
				long vehicle_index = state->deployed_weapon_index;

				result = g_actor_behavior_result_none;
				if (vehicle_index != NONE)
				{
					s_vehicle_tag_view *tag = (s_vehicle_tag_view *)g_tag_instances[object_get(vehicle_index)->tag_index & 0xffff].bytes;
					short seat_index;

					for (seat_index = 0; seat_index < tag->seat_count; seat_index++)
					{
						s_vehicle_seat_view *seat = &tag->seats[seat_index];

						if (TEST_FIELD_BIT(seat->flags.controls_weapon))
						{
							if (seat_index != NONE && unit_seat_find_seated_child(vehicle_index, seat_index) == NONE)
							{
								long player_hint_get_unit = actor->unit_index;
								s_unit_request action;

								action.vehicle_entry.object_index = vehicle_index;
								action.type = _unit_request_vehicle_entry;
								action.vehicle_entry.seat_index = seat_index;
								action.vehicle_entry.skips_entry_animation = false;
								action.vehicle_entry.forces_seat_entry = false;
								unit_request_dispatch(player_hint_get_unit, &action);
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
		!(actor_get(actor_index)->has_valid_path && actor_get(actor_index)->route_status == 1) &&
		actor_get(actor_index)->route_status != 2)
	{
		s_slot_82_data *state = (s_slot_82_data *)slot->local_variables;
		s_actor_point_target target;
		long sector_index = NONE;
		long position_reference = NONE;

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
			actor_choose_deployment_position(actor_index, state->excluded_positions, state->excluded_count, &target, &sector_index, &position_reference);
		}
		if (position_reference == NONE)
		{
			result = false;
			goto done;
		}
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
		if (state->excluded_count < 4)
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

	if (actor->route_status == 2 && state->has_facing)
	{
		actor->aiming_mode = 4;
		actor->aiming_direction_type = 4;
		actor->aiming_target.point = state->facing;
		actor->requests_precise_facing = true;
	}
}

// Clears a matching index at slot +0x10, such as a deployed weapon or an ally to collect.
// @retail 0x1c1520
void __stdcall actor_behavior_clear_matching_slot_index(long actor_index, s_slot *slot, long index)
{
	s_slot_82 *state = (s_slot_82 *)slot;

	if (state->deployed_weapon_index == index)
	{
		state->deployed_weapon_index = NONE;
	}
}

s_slot_handler_2 g_actor_behavior_deploy_weapon =
{
	{
		0x82, 2, 0x1ff8, -2, 0,
		actor_behavior_deploy_weapon_priority, actor_behavior_deploy_weapon_evaluate, actor_behavior_deploy_weapon_start, 0, NONE, {0},
		0, 0, actor_behavior_clear_matching_slot_index, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_deploy_weapon_move, slot_proc_nothing, actor_behavior_deploy_weapon_control
};
