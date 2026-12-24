// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_shared_records.h"
#include "normalize3d.h"
#include <math.h>

__forceinline s_firing_position *firing_position_get(long reference);

/* slot handler 0x82 (g_actor_behavior_deploy_weapon), and the firing position search it uses */

struct s_slot_82
{
	s_slot_header header;
	bool unknown0c;
	byte unknown0d[3];
	long unknown10;
	point3f unknown14;
	bool unknown20;
	bool unknown21;
	byte unknown22[2];
	long unknown24;
	long unknown28[4];
	short unknown38;
	byte unknown3a[0x40 - 0x3a];
};

/* the same slot's data block after the header (s_slot's unknownc), as
   actor_behavior_deploy_weapon_evaluate reads it */
struct s_slot_82_data
{
	bool unknown00;
	byte unknown01[3];
	long unknown04;
	point3f unknown08;
	bool unknown14;
	bool unknown15;
	byte unknown16[2];
	long unknown18;
	long unknown1c[4];
	short unknown2c;
	byte unknown2e[0x34 - 0x2e];
};

/* the prop state as these callbacks read it: the position at +4 */
struct s_prop_state_point
{
	long unknown00;
	point3f position;
};

/* the object's tag as actor_behavior_deploy_weapon_evaluate reads it: the seats of the vehicle
   (0xb0 bytes each) */
struct s_vehicle_seat_view
{
	struct
	{
		dword unknown0 : 3;
		dword bit3 : 1;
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

/* the farthest a firing position may be from the actor */
real g_actor_behavior_deploy_max_range = 25.0f;

/* a point target's position: its point, or where path_node_point_to_world puts the
   target of its type */
PRIVATE inline void actor_point_target_position(s_actor_point_target const *target, point3f *position)
{
	if (target->output_index == NONE || !path_node_point_to_world(target->output_index, &target->point, position))
	{
		*position = target->point;
	}
}

// Chooses a reachable firing position by path length, distance to the target and facing toward it.
// @retail 0x1c0b80
bool actor_choose_deployment_position(long actor_index, long const *excluded, short excluded_count,
	s_actor_point_target *target, long *unknown, long *reference)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (actor->prop_index != NONE)
	{
		s_scenario_firing_view *scenario = (s_scenario_firing_view *)g_scenario;
		point3f *prop_position = &((s_prop_state_point *)prop_node_state(prop_node_get(actor->prop_index)))->position;

		if (scenario->zone_set_count > 0)
		{
			s_firing_zone_set *zone_set = scenario->zone_sets;
			real best_cost = 3.4028235e38f;
			s_path_source source;
			s_path_settings settings;
			byte *buffer;
			short zone_index;

			actor_initialize_path_source(actor_index, &source);
			source.unknown45 = true;
			source.unknown48 = g_actor_behavior_deploy_max_range;
			actor_build_path_settings(actor_index, &settings);
			buffer = ai_scratch_buffer_get();
			path_search_initialize((s_path_search_state *)buffer, NULL, &settings, &source, 0);
			path_search_run(buffer);
			for (zone_index = 0; zone_index < zone_set->zone_count; zone_index++)
			{
				s_firing_zone *zone = &zone_set->zones[zone_index];

				if ((zone->flags & 2) && zone->bsp_index == g_scenario_loaded_structure)
				{
					short position_index;

					for (position_index = 0; position_index < zone->position_count; position_index++)
					{
						long position_reference = (zone_index << 16) | (word)position_index;
						s_firing_position *position;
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
						position = &zone->positions[position_index];
						position_target = &position->target;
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
						path_estimate_distance(buffer, position->unknown30, position_target, &path_distance, 0, 0);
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

								facing.i = (real)cos(position->facing);
								facing.j = (real)sin(position->facing);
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
								*target = position->target;
								*unknown = position->unknown30;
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
		state->unknown21 = true;
		state->unknown24 = reference;
	}
}

// Returns priority three when the actor has a deployable weapon and a target and can start placement.
// @retail 0x1c10a0
short __stdcall actor_behavior_deploy_weapon_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->unknown22a && !actor->unknown223 && actor->prop_index != NONE)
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
	s_actor_view *local_2 = actor_get(actor_index);
	s_actor_view *local_4 = actor_get(actor_index);
	local_2->unknown50c = false;
	local_2->unknown5ac = NONE;
	local_2->unknown5b0 = NONE;
	local_4->unknown5b4 = 0;
	local_4->unknown5b6 = 0;
	local_4->unknown4ac = 0;
	local_4->unknown504 = 0;
	state->unknown0c = false;
	state->unknown10 = NONE;
	state->unknown38 = 0;
	state->unknown20 = false;
	return true;
}

// Requests weapon deployment once aligned, then asks the unit to take the vacant seat on the weapon.
// @retail 0x1c1160
short __stdcall actor_behavior_deploy_weapon_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_continue;
	s_slot_82_data *state = (s_slot_82_data *)slot->unknownc;

	if (actor_get(actor_index)->unknown504 == 2)
	{
		s_actor_view *actor = actor_get(actor_index);
		long unit_index;

		if (bool vector_request = actor->unknown22a)
		{
			unit_index = actor->unknown018;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				real alignment = 1.0f;

				if (state->unknown14)
				{
					alignment = dot3f((vector3f *)&state->unknown08, &actor->unknown290);
				}
				if (alignment > 0.9f)
				{
					s_unit_request request;

					request.type = 0x35;
					request.type35.has_vector = state->unknown14;
					if (state->unknown14)
					{
						request.type35.vector = *(vector3f *)&state->unknown08;
					}
					state->unknown00 = unit_request_dispatch(actor->unknown018, &request);
				}
			}
		}
		else
		{
			unit_index = actor->unknown018;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				long vehicle_index = state->unknown04;

				result = g_actor_behavior_result_none;
				if (vehicle_index != NONE)
				{
					s_vehicle_tag_view *tag = (s_vehicle_tag_view *)g_tag_instances[object_get(vehicle_index)->tag_index & 0xffff].bytes;
					short seat_index;

					for (seat_index = 0; seat_index < tag->seat_count; seat_index++)
					{
						s_vehicle_seat_view *seat = &tag->seats[seat_index];

						if (TEST_FIELD_BIT(seat->flags.bit3))
						{
							if (seat_index != NONE && unit_seat_find_seated_child(vehicle_index, seat_index) == NONE)
							{
								long request_unit = actor->unknown018;
								s_unit_request action;

								action.type1c.object_index = vehicle_index;
								action.type = 0x1c;
								action.type1c.seat_index = seat_index;
								action.type1c.unknowna = false;
								action.type1c.unknownb = false;
								unit_request_dispatch(request_unit, &action);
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

// Tries to reach the specified or best firing position and remembers up to four failed choices.
// @retail 0x1c1320
bool __stdcall actor_behavior_deploy_weapon_move(long actor_index, s_slot *slot)
{
	bool result = true;

	if (actor_get(actor_index)->unknown040 &&
		!(actor_get(actor_index)->unknown50c && actor_get(actor_index)->unknown504 == 1) &&
		actor_get(actor_index)->unknown504 != 2)
	{
		s_slot_82_data *state = (s_slot_82_data *)slot->unknownc;
		s_actor_point_target target;
		long target_index = NONE;
		long position_reference = NONE;

		if (state->unknown15)
		{
			s_firing_position *position;

			position_reference = state->unknown18;
			position = firing_position_get(position_reference);
			target = position->target;
			target_index = position->unknown30;
		}
		else
		{
			actor_choose_deployment_position(actor_index, state->unknown1c, state->unknown2c, &target, &target_index, &position_reference);
		}
		if (position_reference == NONE)
		{
			result = false;
			goto done;
		}
		if (actor_set_point_goal(actor_index, &target, target_index, NONE, false))
		{
			s_firing_position *position = firing_position_get(position_reference);

			state->unknown08.x = (real)cos(position->facing);
			state->unknown08.y = (real)sin(position->facing);
			state->unknown08.z = 0.0f;
			state->unknown14 = true;
			result = true;
			goto done;
		}
		if (state->unknown2c < 4)
		{
			state->unknown1c[state->unknown2c++] = position_reference;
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

	if (actor->unknown504 == 2 && state->unknown20)
	{
		actor->unknown41c = 4;
		actor->unknown420 = 4;
		actor->unknown424.point = state->unknown14;
		actor->unknown44d = true;
	}
}

// Clears the object index saved in the behavior when that object goes away.
// @retail 0x1c1520
void __stdcall actor_behavior_release_object(long actor_index, s_slot *slot, long index)
{
	s_slot_82 *state = (s_slot_82 *)slot;

	if (state->unknown10 == index)
	{
		state->unknown10 = NONE;
	}
}

s_slot_handler_2 g_actor_behavior_deploy_weapon =
{
	{
		0x82, 2, 0x1ff8, -2, 0,
		actor_behavior_deploy_weapon_priority, actor_behavior_deploy_weapon_evaluate, actor_behavior_deploy_weapon_start, 0, NONE, {0},
		0, 0, actor_behavior_release_object, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_deploy_weapon_move, slot_proc_nothing, actor_behavior_deploy_weapon_control
};
