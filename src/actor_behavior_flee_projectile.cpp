// @flags /O2 /arch:SSE /Gr
/* The panic of an actor with a projectile stuck to its unit, which runs about for a while (behavior 0xc).
   Also here: the trigger that smashes an obstacle in the actor's path (8), and the planning of a grenade
   throw, which checks that no friend is near the point. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_object_iterators.h"
#include "actor_shared_records.h"
#include "animation_graph_lookups.h"
#include "object_tag_definitions.h"
#include "axis_rotation.h"

/* The state of the behavior: the ticks left, and the direction to run in (point). */
struct s_slot_0c_state
{
	s_slot_header header;
	short timer;
	byte unknown0e[2];
	point3f point;
	real unknown1c;
};

/* The part of a unit used here: where the data of its actions starts within it. */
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

// Returns priority three when the actor has a unit, else zero.
// @retail 0x2551c0
short __stdcall actor_behavior_flee_projectile_priority(long actor_index)
{
	short priority = 0;
	s_actor_view *actor = actor_get(actor_index);
	priority = actor->unit_index == NONE ? priority : 3;
	return priority;
}

/* How good a turned direction is: how close it stays to forward, times the share of the 5 units that the
   trace along it covered. */
static inline real direction_score(vector3f const *forward_direction, vector3f const *turned_direction, real distance)
{
	vector3f const *forward = forward_direction;
	vector3f const *direction = turned_direction;
	real alignment = dot3f(forward, direction) + 1.f;
	real reach = distance * 0.2f;
	return alignment * reach;
}

// Starts up to ten seconds of wandering along the actor's horizontal heading. With ground contact and
// a valid sector, the actor tries eight directions and favors open paths close to its forward direction.
// If none scores above zero it keeps the initial heading.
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

// Ends the unit's wandering: clears the state flag that unit_begin_wandering set.
// @retail 0x255520
void __stdcall actor_behavior_flee_projectile_stop(long actor_index, s_slot *slot)
{
	dword *flags = &handler_object_get(actor_get(actor_index)->unit_index)->creature_controller_type;
	*flags &= ~0x200000;
}

// Ends the behavior by its timer, which is cut to half a second once no projectile (object type 5) is
// attached to the unit.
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

// Requests direct movement along the chosen direction with animation mode 0x4000089.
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

// Tells whether the way from a point is clear for 1.5 units, and how far it reaches. An edge with flag 4 in
// its second flag byte does not block.
// @retail 0x2556b0
bool actor_obstacle_side_is_clear(point3f const *origin, vector3f const *direction, long sector_index, real *reach)
{
	s_pathfinding_data *pathfinding = (s_pathfinding_data *)pathfinding_get_current_block();
	s_sector_trace_result trace;
	path_trace_sectors(pathfinding, origin, sector_index, NONE, direction, 1.5f, NULL, (s_path_trace_result *)&trace);
	if (trace.blocked)
	{
		long blocking_edge = trace.edge_index;
		if (blocking_edge >= 0 && blocking_edge < *(long *)pathfinding->edge_count)
		{
			s_pathfinding_edge const *edge = pathfinding->edges + blocking_edge;
			byte const *edge_bytes = (byte const *)edge;
			if (edge_bytes[5] & 4)
			{
				trace.distance = 1.5f;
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

/* Walks the clumps, which are the groups of actors, only while the ai is active. */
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

/* The next clump, or NULL. Forced inline to match the original's code. */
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

// Counts enemies inside enemy_radius and checks for nonhostile units inside the larger radius, including
// the actor itself. Only clumps centered less than 6 units beyond that range qualify. If team 1 is not
// an enemy, any player unit inside the larger radius also counts as a friend.
// @retail 0x255d60
bool actor_has_friend_near_point(long actor_index, point3f const *point, real enemy_radius, real friend_radius, short *enemy_count)
{
	real friend_range = enemy_radius > friend_radius ? enemy_radius : friend_radius;
	s_actor_view *actor = actor_get(actor_index);
	bool is_friend_near = false;
	long enemies_near = 0;
	real friend_range_squared = friend_range * friend_range;
	real enemy_radius_squared = enemy_radius * enemy_radius;
	s_clump_datum_walk clump_walk;
	clump_datum_walk_new(&clump_walk);
	for (;;)
	{
		s_clump_member_view *clump = clump_datum_walk_next(&clump_walk);
		if (!clump)
		{
			break;
		}
		bool is_hostile = game_is_team_hostile(actor->team, clump->team);
		vector3f clump_offset;
		vector3d_from_points3d(&clump->center, point, &clump_offset);
		if (sqrt(length_sq3f(&clump_offset)) < friend_range + 6.0)
		{
			s_clump_member_iterator member_iterator;
			s_actor_view *member;
			member_iterator.next_index = clump->first_actor_index;
			member_iterator.index = NONE;
			while ((member = element_502420_member_next(&member_iterator)) != NULL)
			{
				if (member->unit_index != NONE)
				{
					point3f member_position;
					vector3f member_offset;
					object_get_world_position(member->unit_index, &member_position);
					vector3d_from_points3d(point, &member_position, &member_offset);
					real distance_squared = length_sq3f(&member_offset);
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
	if (!is_friend_near && !team_is_enemy(actor->team, 1))
	{
		s_record_pool_iterator player_iterator;
		player_iterator.data = g_player_records;
		player_iterator.index = NONE;
		for (;;)
		{
			byte *player = data_iterator_next_calling(&player_iterator);
			if (!player)
			{
				break;
			}
			long player_unit = *(long *)(player + 0x2c);
			if (player_unit != NONE)
			{
				vector3f player_offset;
				vector3d_from_points3d(point, &object_get(player_unit)->bounds_center, &player_offset);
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

struct s_unit_animation_names_view
{
	byte field_0[0x68];
	long graph_tag_index;
	byte field_6c[4];
	long mode;
	long weapon_class;
	long weapon_type;
};

/* The part of an actor that keeps its planned grenade throw. */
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
bool __stdcall actor_prepare_grenade_throw(s_path_node_position const *target_point, long actor_index, long prop_index, long target_vehicle, bool tracks_target);

// Requires a clump and a throw animation. A point directly to either side is allowed, but one behind
// the actor or at the same horizontal position is not. Checks range, target validity and nearby friends
// before preparing the throw.
// @retail 0x255b10
bool actor_plan_grenade_throw(long actor_index, s_path_node_position const *target_point, long prop_index, bool tracks_target)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	long target_vehicle = NONE;
	point3f world_point;
	if (target_point->output_index == NONE || !path_node_point_to_world(target_point->output_index, &target_point->point, &world_point))
	{
		world_point = target_point->point;
	}
	long thrower_unit = actor->unit_index;
	byte *unit = (byte *)object_get(thrower_unit);
	s_unit_animation_names_view *animation_names = (s_unit_animation_names_view *)(unit + *(short *)(unit + 0x12a));
	long animation_mode = animation_names->mode;
	if (animation_mode == NONE)
	{
		animation_mode = 0x6000086;
	}
	c_animation_in_graph throw_animation = ((s_graph_tag *)g_tag_instances[animation_names->graph_tag_index & 0xffff].bytes)->overlay_get(
		animation_mode, animation_names->weapon_class, animation_names->weapon_type, 0xd000021, NULL, NULL, NULL);
	if ((throw_animation.index != NONE || unit_animation_has_action(thrower_unit, 0x7000101, 0xd000021)) && actor->clump_object_index != NONE)
	{
		point2f direction;
		direction.x = world_point.x - actor->position.x;
		direction.y = world_point.y - actor->position.y;
		if (normalize2d(&direction) > 0.f &&
			actor->forward.i * direction.x + actor->forward.j * direction.y >= 0.f)
		{
			byte *grenade_settings = (byte *)actor_get_current_grenade_settings(actor_index);
			if (grenade_settings && actor_is_grenade_target_valid(actor_index, prop_index, &world_point, &target_vehicle))
			{
				short enemy_count;
				if (!actor_has_friend_near_point(actor_index, &world_point, *(real *)(grenade_settings + 0xc), *(real *)(grenade_settings + 0x20), &enemy_count) &&
					actor_prepare_grenade_throw(target_point, actor_index, prop_index, target_vehicle, tracks_target))
				{
					result = true;
				}
			}
		}
	}
	return result;
}

// Plans the actor's pending grenade throw again from its saved values, to see whether it is still possible.
// @retail 0x255ce0
bool actor_refresh_grenade_throw(long actor_index)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	byte *unit = (byte *)object_get(actor->unit_index);
	if (!unit_animation_blocks_new_action(actor->unit_index) && *(real *)(unit + 0xf8) == 0.f)
	{
		s_actor_grenade_plan_view *plan = (s_actor_grenade_plan_view *)actor;
		result = actor_plan_grenade_throw(actor_index, &plan->planned_destination, plan->prop_index, plan->tracks_target);
	}
	return result;
}

long character_movement_settings_get(long character_index);
void path_find_root_ground_point(long object_index, long *location_index, s_location_view *location);
bool unit_animation_get_timing(long unit_index, long mode, long set, short *event_ticks, real *distance, short *duration_ticks, real *event_distance);
short __stdcall actor_behavior_smash_obstacle_trigger(long actor_index, s_slot *slot);

s_slot_handler_0 g_actor_behavior_smash_obstacle = {8, 0, 0, -2, 0, actor_behavior_smash_obstacle_trigger};

// Requests a smash while moving nearly straight at the obstacle. The gap must be below 1.33 times the
// travel to the animation event, or below 0.4 units if timing is unavailable. The trigger starts no
// other behavior.
// @retail 0x255740
short __stdcall actor_behavior_smash_obstacle_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->blocking_object_index != NONE && actor->obstacle_action == 2)
	{
		long unit_index = actor->unit_index;
		if (!unit_animation_blocks_new_action(unit_index) && actor->is_moving)
		{
			long obstacle_index = actor->blocking_object_index;
			s_slot_object_view *obstacle = object_get(obstacle_index);
			vector3f path_heading = actor->path_direction;
			path_heading.k = 0.f;
			vector3f facing = actor->forward;
			facing.k = 0.f;
			real path_length = vector3f_normalize_get_length(&path_heading);
			real heading_length = 0.f;
			if (path_length > 0.f)
				heading_length = vector3f_normalize_get_length(&facing);
			if (heading_length > 0.f)
			{
				real actor_radius = *(real *)((byte *)character_movement_settings_get(actor->character_index) + 4);
				vector3f obstacle_offset;
				vector3d_from_points3d(&actor->position, &obstacle->bounds_center, &obstacle_offset);
				real forward_distance = dot3f(&obstacle_offset, &path_heading);
				if (forward_distance > 0.f)
				{
					real size = obstacle->bounds_radius;
					if (size + actor_radius + path_length > forward_distance)
					{
						vector3f left_direction;
						left_direction.i = 0.f - path_heading.j;
						left_direction.j = path_heading.i;
						left_direction.k = 0.f;
						real side_offset = dot3f(&obstacle_offset, &left_direction);
						if (fabs(side_offset) < (size + actor_radius) * 0.6f)
						{
							s_slot_object_view *unit = object_get(actor->unit_index);
							if (unit->type == 0)
								forward_distance -= ((s_biped_definition *)g_tag_instances[unit->tag_index & 0xffff].bytes)->biped.physics.radius;
							forward_distance -= obstacle->bounds_radius;
							if (dot3f(&facing, &path_heading) > 0.95f)
							{
								// Prefer the obstacle's side if clear. Otherwise compare reaches adjusted for
								// its offset, favoring right (2) on ties. If neither reach exceeds 0.5 units,
								// side 0 uses the same timing as left (1).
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
									if (actor_obstacle_side_is_clear(&obstacle_location.point.point, &left_direction, obstacle_sector, &left_reach) && side_offset > 0.f)
										smash_side = 1;
									else
									{
										if (actor_obstacle_side_is_clear(&obstacle_location.point.point, &right_direction, obstacle_sector, &right_reach) && side_offset < 0.f)
											smash_side = 2;
										else if ((left_reach > right_reach ? left_reach : right_reach) > 0.5f)
										{
											left_reach += side_offset;
											right_reach -= side_offset;
											smash_side = left_reach > right_reach ? 1 : 2;
										}
										else
											smash_side = 0;
									}
								}
								long animation_name;
								switch (smash_side)
								{
								case 0:
								case 1:
									animation_name = 0xa00022d;
									break;
								case 2:
									animation_name = 0xb00022e;
									break;
								}
								short event_ticks, duration_ticks;
								real event_distance, total_distance;
								if (unit_animation_get_timing(actor->unit_index, 0x7000101, animation_name, &event_ticks, &event_distance, &duration_ticks, &total_distance)
									? event_distance * 1.33f > forward_distance : 0.4f > forward_distance)
								{
									s_unit_request request;
									*(short *)request.arguments = smash_side;
									*(long *)(request.arguments + 4) = actor->blocking_object_index;
									request.type = 0x29;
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
