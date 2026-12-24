// @flags /O2 /arch:SSE /Gr
/* ACTOR_BEHAVIOR_FLEE_PROJECTILE.CPP: slot handler 0xc (handler at g_actor_behavior_flee_projectile) */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_object_iterators.h"
#include "actor_shared_records.h"
#include "animation_graph_lookups.h"
#include "object_tag_definitions.h"
#include "axis_rotation.h"

/* the slot state of handler 0xc */
struct s_slot_0c_state
{
	s_slot_header header;
	short timer;
	byte unknown0e[2];
	point3f point;
	real unknown1c;
};

/* the unit's offset at +0x346 */
struct s_unit_0c_view
{
	byte unknown000[0x346];
	short actions_offset;
};

real vector3f_normalize_get_length(vector3f *v);
bool path_can_use_ground_contact(long object_index);
long pathfinding_get_current_block(void);
void unit_begin_wandering(long unit_index);
bool unit_request_by_type(long unit_index, long type);

short g_actor_behavior_flee_projectile_done = -1;
short g_actor_behavior_flee_projectile_continue = -2;

short __stdcall actor_behavior_flee_projectile_priority(long actor_index);
short __stdcall actor_behavior_flee_projectile_evaluate(long actor_index, s_slot *slot, bool active);
bool __stdcall actor_behavior_flee_projectile_start(long actor_index, s_slot *slot);
void __stdcall actor_behavior_flee_projectile_stop(long actor_index, s_slot *slot);
void __stdcall actor_behavior_flee_projectile_update_movement(long actor_index, s_slot *slot);

s_slot_handler_2 g_actor_behavior_flee_projectile =
{
	{
		0xc, 2, NONE, -2, 0,
		actor_behavior_flee_projectile_priority, actor_behavior_flee_projectile_evaluate, actor_behavior_flee_projectile_start, actor_behavior_flee_projectile_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)slot_start_true, 0, actor_behavior_flee_projectile_update_movement
};

// Rates the behavior: 3 when the actor has a unit, else 0.
// @retail 0x2551c0
short __stdcall actor_behavior_flee_projectile_priority(long actor_index)
{
	short local_0 = 0;
	s_actor_view *local_1 = actor_get(actor_index);
	local_0 = local_1->unit_index == NONE ? local_0 : 3;
	return local_0;
}

/* how good a turned direction is: how close it stays to forward, scaled by
   how far the trace along it reached */
static inline real direction_score(vector3f const *forward_direction, vector3f const *turned_direction, real distance)
{
	vector3f const *forward = forward_direction;
	vector3f const *direction = turned_direction;
	real alignment = dot3f(forward, direction) + 1.f;
	real reach = distance * 0.2f;
	return alignment * reach;
}

// Picks the most open of eight directions to run in, for up to ten seconds, and gets the unit going.
// @retail 0x2551f0
bool __stdcall actor_behavior_flee_projectile_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_0c_state *state = (s_slot_0c_state *)slot;
	bool result = false;

	if (actor->unit_index == NONE)
	{
		goto done;
	}

	state->timer = g_game_time_globals->ticks_per_second * 10;
	*(vector3f *)&state->point = actor->forward;
	state->point.z = 0.f;
	if (vector3f_normalize_get_length((vector3f *)&state->point) > 0.f)
	{
		if (path_can_use_ground_contact(actor->unit_index))
		{
			actor_update_path_location(actor_index);
			if (actor->location.sector_index != NONE)
			{
				s_pathfinding_data *pathfinding = (s_pathfinding_data *)pathfinding_get_current_block();
				real best_score = 0.f;
				bool found = false;
				vector3f forward;
				vector3f best_direction;

				path_node_vector_from_world(actor->location.point.output_index, &actor->forward, &forward);
				for (short i = 0; i < 8; i++)
				{
					real angle = (real)i * 0.7853982f;
					vector3f direction = forward;
					s_path_trace_result trace;

					vector3d_rotate_about_axis(&direction, g_real_math_up3d, (real)sin(angle), (real)cos(angle));
					path_trace_sectors(actor->location.sector_index, &actor->location.point.point, &trace, pathfinding,
						&actor->location.point.point, NONE, &direction, 5.f, 0);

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
					path_node_vector_from_world(actor->location.point.output_index, &best_direction, (vector3f *)&state->point);
				}
			}
		}

		unit_begin_wandering(actor->unit_index);
		s_unit_0c_view *unit = (s_unit_0c_view *)object_get(actor->unit_index);
		if (*(short *)((byte *)unit + unit->actions_offset + 0x36) != 0)
		{
			unit_request_by_type(actor->unit_index, 0x27);
		}
		result = true;
	}
done:
	return result;
}

// Clears the unit flag that the behavior set when it started.
// @retail 0x255520
void __stdcall actor_behavior_flee_projectile_stop(long actor_index, s_slot *slot)
{
	dword *flags = &handler_object_get(actor_get(actor_index)->unit_index)->creature_controller_type;
	*flags &= ~0x200000;
}

// Ends the behavior by its timer, cut to half a second once no projectile is attached to the unit.
// @retail 0x255570
short __stdcall actor_behavior_flee_projectile_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_0c_state *state = (s_slot_0c_state *)slot;
	short result = g_actor_behavior_flee_projectile_continue;

	state->timer--;
	if (state->timer <= 0)
	{
		return g_actor_behavior_flee_projectile_done;
	}

	if (state->timer > real_to_long(g_game_time_globals->ticks_per_second * 0.5f))
	{
		s_actor_view *actor = actor_get(actor_index);

		if (actor->unit_index != NONE)
		{
			long child_index = handler_object_get(actor->unit_index)->first_child_index;

			while (child_index != NONE)
			{
				s_handler_object_view *child = handler_object_get(child_index);
				if (child->type == 5)
				{
					return result;
				}
				child_index = child->next_object_index;
			}

			state->timer = (short)real_to_long(g_game_time_globals->ticks_per_second * 0.5f);
		}
	}

	return result;
}

// Makes the actor face and run in the direction it picked.
// @retail 0x255660
void __stdcall actor_behavior_flee_projectile_update_movement(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_0c_state *state = (s_slot_0c_state *)slot;

	actor->direct_movement_vector = *(vector3f *)&state->point;
	actor->requested_animation_mode = 0x4000089;
	actor->has_direct_movement = true;
}

struct s_actor_obstacle_edge_view
{
	byte field_0[4];
	word field_4;
	byte field_6[10];
};

// Tells whether the way from a point is clear for 1.5 units, and how far it reaches.
// @retail 0x2556b0
bool actor_obstacle_side_is_clear(point3f const *arg_0, vector3f const *arg_1, long arg_2, real *arg_3)
{
	s_pathfinding_data *local_0 = (s_pathfinding_data *)pathfinding_get_current_block();
	s_sector_trace_result local_2;
	path_trace_sectors(local_0, arg_0, arg_2, NONE, arg_1, 1.5f, NULL, (s_path_trace_result *)&local_2);
	if (local_2.blocked)
	{
		long local_5 = local_2.edge_index;
		if (local_5 >= 0 && local_5 < *(long *)local_0->edge_count)
		{
			s_pathfinding_edge const *local_6 = local_0->edges + local_5;
			byte const *local_7 = (byte const *)local_6;
			if (local_7[5] & 4)
			{
				local_2.distance = 1.5f;
				local_2.blocked = false;
			}
		}
	}
	if (arg_3)
	{
		*arg_3 = local_2.distance;
	}
	return !local_2.blocked;
}

struct s_clump_member_view
{
	byte field_0[4];
	point3f center;
	short field_10;
	short team;
	long field_14;
	long first_actor_index;
};

point3f *object_get_world_position(long object_index, point3f *result);

/* walks the clumps of g_clumps, only while the ai is active */
struct s_clump_datum_walk
{
	s_data_datum_iterator iterator;
	long clump_index;
};

static inline void clump_datum_walk_new(s_clump_datum_walk *iterator)
{
	if (g_ai_shared_state->active)
	{
		iterator->iterator.data = g_clumps;
		iterator->iterator.index = NONE;
		iterator->iterator.datum_index = NONE;
	}
}

/* the next clump, or NULL; retail inlines it with the index scan, where LTCG
   keeps a plain inline out of line */
PRIVATE __forceinline s_clump_member_view *clump_datum_walk_next(s_clump_datum_walk *iterator)
{
	s_clump_member_view *clump = NULL;

	if (g_ai_shared_state->active)
	{
		s_record_pool *data = iterator->iterator.data;
		long index = data_next_absolute_index_inlined(data, iterator->iterator.index + 1);
		byte *datum;

		if (index != NONE)
		{
			datum = data->data + data->size * index;
			iterator->iterator.index = index;
			iterator->iterator.datum_index = (*(short *)datum << 16) | index;
		}
		else
		{
			iterator->iterator.index = data->maximum_count;
			iterator->iterator.datum_index = NONE;
			datum = 0;
		}
		iterator->iterator.datum = datum;
		if (datum)
			clump = (s_clump_member_view *)datum;
		iterator->clump_index = iterator->iterator.datum_index;
	}
	return clump;
}

// Tells whether an ally or a friendly player is near a point, and counts the enemies near it.
// @retail 0x255d60
bool actor_has_friend_near_point(long arg_0, point3f const *arg_1, real arg_2, real arg_3, short *arg_4)
{
	real local_20 = arg_2 > arg_3 ? arg_2 : arg_3;
	s_actor_view *local_0 = actor_get(arg_0);
	bool local_3 = false;
	long local_4 = 0;
	real local_1 = local_20 * local_20;
	real local_2 = arg_2 * arg_2;
	s_clump_datum_walk local_5;
	clump_datum_walk_new(&local_5);
	for (;;)
	{
		s_clump_member_view *local_6 = clump_datum_walk_next(&local_5);
		if (!local_6)
		{
			break;
		}
		bool local_8 = game_is_team_hostile(local_0->team, local_6->team);
		vector3f local_9;
		vector3d_from_points3d(&local_6->center, arg_1, &local_9);
		if (sqrt(length_sq3f(&local_9)) < local_20 + 6.0)
		{
			s_clump_member_iterator local_10;
			s_actor_view *local_11;
			local_10.next_index = local_6->first_actor_index;
			local_10.index = NONE;
			while ((local_11 = element_502420_member_next(&local_10)) != NULL)
			{
				if (local_11->unit_index != NONE)
				{
					point3f local_12;
					vector3f local_13;
					object_get_world_position(local_11->unit_index, &local_12);
					vector3d_from_points3d(arg_1, &local_12, &local_13);
					real local_14 = length_sq3f(&local_13);
					if (local_8)
					{
						if (local_2 > local_14)
						{
							local_4++;
						}
					}
					else if (local_1 > local_14)
					{
						local_3 = true;
						break;
					}
				}
			}
		}
	}
	if (!local_3 && !team_is_enemy(local_0->team, 1))
	{
		s_record_pool_iterator local_15;
		local_15.data = g_player_records;
		local_15.index = NONE;
		for (;;)
		{
			byte *local_17 = data_iterator_next_calling(&local_15);
			if (!local_17)
			{
				break;
			}
			long local_18 = *(long *)(local_17 + 0x2c);
			if (local_18 != NONE)
			{
				vector3f local_19;
				vector3d_from_points3d(arg_1, &object_get(local_18)->bounds_center, &local_19);
				if (local_1 > length_sq3f(&local_19))
				{
					local_3 = true;
					break;
				}
			}
		}
	}
	if (arg_4)
	{
		*arg_4 = (short)local_4;
	}
	return local_3;
}

struct s_unit_animation_names_view
{
	byte field_0[0x68];
	long graph_tag_index;
	byte field_6c[4];
	long mode;
	long weapon_class;
	long weapon_type;
};

struct s_actor_grenade_plan_view
{
	byte field_0[0x7cc];
	bool tracks_target;
	byte field_7cd[3];
	s_path_node_position planned_destination;
	long prop_index;
};

real normalize2d(point2f *v);
bool unit_animation_has_action(long unit_index, long mode, long set);
void *actor_get_current_grenade_settings(long actor_index);
bool actor_is_grenade_target_valid(long actor_index, long prop_index, point3f const *point, long *target);
bool __stdcall actor_prepare_grenade_throw(s_path_node_position const *arg_0, long arg_4, long arg_1, long arg_2, bool arg_3);

// Plans a grenade throw at a point when the actor can make it and no ally is too close to the point.
// @retail 0x255b10
bool actor_plan_grenade_throw(long arg_0, s_path_node_position const *arg_1, long arg_2, bool arg_3)
{
	s_actor_view *local_0 = actor_get(arg_0);
	bool result = false;
	long local_2 = NONE;
	point3f local_3;
	if (arg_1->output_index == NONE || !path_node_point_to_world(arg_1->output_index, &arg_1->point, &local_3))
	{
		local_3 = arg_1->point;
	}
	long local_4 = local_0->unit_index;
	byte *local_5 = (byte *)object_get(local_4);
	s_unit_animation_names_view *local_6 = (s_unit_animation_names_view *)(local_5 + *(short *)(local_5 + 0x12a));
	long local_7 = local_6->mode;
	if (local_7 == NONE)
	{
		local_7 = 0x6000086;
	}
	c_animation_in_graph local_8 = ((s_graph_tag *)g_tag_instances[local_6->graph_tag_index & 0xffff].bytes)->overlay_get(
		local_7, local_6->weapon_class, local_6->weapon_type, 0xd000021, NULL, NULL, NULL);
	if ((local_8.index != NONE || unit_animation_has_action(local_4, 0x7000101, 0xd000021)) && local_0->clump_object_index != NONE)
	{
		point2f local_9;
		local_9.x = local_3.x - local_0->position.x;
		local_9.y = local_3.y - local_0->position.y;
		if (normalize2d(&local_9) > 0.f &&
			local_0->forward.i * local_9.x + local_0->forward.j * local_9.y >= 0.f)
		{
			byte *local_10 = (byte *)actor_get_current_grenade_settings(arg_0);
			if (local_10 && actor_is_grenade_target_valid(arg_0, arg_2, &local_3, &local_2))
			{
				short local_11;
				if (!actor_has_friend_near_point(arg_0, &local_3, *(real *)(local_10 + 0xc), *(real *)(local_10 + 0x20), &local_11) &&
					actor_prepare_grenade_throw(arg_1, arg_0, arg_2, local_2, arg_3))
				{
					result = true;
				}
			}
		}
	}
	return result;
}

// Plans the actor's pending grenade throw again, to see whether it is still possible.
// @retail 0x255ce0
bool actor_refresh_grenade_throw(long arg_0)
{
	bool local_2 = false;
	s_actor_view *local_0 = actor_get(arg_0);
	byte *local_1 = (byte *)object_get(local_0->unit_index);
	if (!unit_animation_blocks_new_action(local_0->unit_index) && *(real *)(local_1 + 0xf8) == 0.f)
	{
		s_actor_grenade_plan_view *local_3 = (s_actor_grenade_plan_view *)local_0;
		local_2 = actor_plan_grenade_throw(arg_0, &local_3->planned_destination, local_3->prop_index, local_3->tracks_target);
	}
	return local_2;
}

long character_movement_settings_get(long arg_0);
void path_find_root_ground_point(long object_index, long *location_index, s_location_view *location);
bool unit_animation_get_timing(long unit_index, long mode, long set, short *event_ticks, real *distance, short *duration_ticks, real *event_distance);
short __stdcall actor_behavior_smash_obstacle_trigger(long arg_0, s_slot *arg_1);

s_slot_handler_0 g_actor_behavior_smash_obstacle = {8, 0, 0, -2, 0, actor_behavior_smash_obstacle_trigger};

// Has the unit smash the obstacle in its path ahead or to the clearer side, once it is in reach.
// @retail 0x255740
short __stdcall actor_behavior_smash_obstacle_trigger(long arg_0, s_slot *arg_1)
{
	s_actor_view *local_0 = actor_get(arg_0);
	if (local_0->blocking_object_index != NONE && local_0->obstacle_action == 2)
	{
		long unit_index = local_0->unit_index;
		if (!unit_animation_blocks_new_action(unit_index) && local_0->is_moving)
		{
			long local_1 = local_0->blocking_object_index;
			s_slot_object_view *local_2 = object_get(local_1);
			vector3f local_3 = local_0->path_direction;
			local_3.k = 0.f;
			vector3f local_4 = local_0->forward;
			local_4.k = 0.f;
			real local_5 = vector3f_normalize_get_length(&local_3);
			real heading_length = 0.f;
			if (local_5 > 0.f)
				heading_length = vector3f_normalize_get_length(&local_4);
			if (heading_length > 0.f)
			{
				real local_6 = *(real *)((byte *)character_movement_settings_get(local_0->character_index) + 4);
				vector3f local_7;
				vector3d_from_points3d(&local_0->position, &local_2->bounds_center, &local_7);
				real local_8 = dot3f(&local_7, &local_3);
				if (local_8 > 0.f)
				{
					real size = local_2->bounds_radius;
					if (size + local_6 + local_5 > local_8)
					{
						vector3f local_10;
						local_10.i = 0.f - local_3.j;
						local_10.j = local_3.i;
						local_10.k = 0.f;
						real local_11 = dot3f(&local_7, &local_10);
						if (fabs(local_11) < (size + local_6) * 0.6f)
						{
							s_slot_object_view *local_12 = object_get(local_0->unit_index);
							if (local_12->type == 0)
								local_8 -= ((s_biped_definition *)g_tag_instances[local_12->tag_index & 0xffff].bytes)->biped.physics.radius;
							local_8 -= local_2->bounds_radius;
							if (dot3f(&local_4, &local_3) > 0.95f)
							{
								short local_17;
								{
									real local_13 = 0.f;
									real local_14 = 0.f;
									long local_15;
									s_location_view local_16;
									path_find_root_ground_point(local_1, &local_15, &local_16);
									vector3f local_25;
									local_25.i = local_10.i * -1.f;
									local_25.j = local_10.j * -1.f;
									local_25.k = local_10.k * -1.f;
									if (actor_obstacle_side_is_clear(&local_16.point.point, &local_10, local_15, &local_13) && local_11 > 0.f)
										local_17 = 1;
									else
									{
										if (actor_obstacle_side_is_clear(&local_16.point.point, &local_25, local_15, &local_14) && local_11 < 0.f)
											local_17 = 2;
										else if ((local_13 > local_14 ? local_13 : local_14) > 0.5f)
										{
											local_13 += local_11;
											local_14 -= local_11;
											local_17 = local_13 > local_14 ? 1 : 2;
										}
										else
											local_17 = 0;
									}
								}
								long local_18;
								switch (local_17)
								{
								case 0:
								case 1:
									local_18 = 0xa00022d;
									break;
								case 2:
									local_18 = 0xb00022e;
									break;
								}
								short local_19, local_21;
								real local_20, local_22;
								if (unit_animation_get_timing(local_0->unit_index, 0x7000101, local_18, &local_19, &local_20, &local_21, &local_22)
									? local_20 * 1.33f > local_8 : 0.4f > local_8)
								{
									s_unit_request local_24;
									*(short *)local_24.arguments = local_17;
									*(long *)(local_24.arguments + 4) = local_0->blocking_object_index;
									local_24.type = 0x29;
									unit_request_dispatch(local_0->unit_index, &local_24);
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
