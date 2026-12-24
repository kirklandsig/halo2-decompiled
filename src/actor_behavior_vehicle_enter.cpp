// @flags /O2 /arch:SSE /Gr
/* How actors get into vehicles. The behavior 0x4c takes one actor or several of a clump to the seats of a
   vehicle. The triggers here start it for a player's vehicle (0x4d), for the vehicle the actor left (0x4e)
   and for the best one in a fight (0x4f). Others send drivers to the squad's areas (0x5f, 0x60) or make them
   crouch (0x5e). Also here: the choice of a seat, and what happens to the squads when an actor has got in. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"
#include "vector_magnitudes.h"
#include "units.h"
#include "ai_clumps.h"
#include "actor_shared_records.h"
#include "actor_path_settings.h"
#include <string.h>
#include "object_surface_lighting.h"
#include <float.h>

static __forceinline long real_to_long(real value);

/* The state of the behavior. element_index is the joint state that the members share; object_index and
   seat_index are the seat, which may be on a unit attached to the vehicle. far_radius limits the distance to
   the vehicle at the start, near_radius the distance on the way. point holds a direction, the one in which
   the actor gets in. The flags: 1 the vehicle must be in reach, 2 the actor does not move, 4 it is near the
   seat, 8 it may choose another seat, 0x20 a vehicle is given, 0x40 a script forces the entry. */
struct s_slot_4c
{
	s_slot_header header;
	byte unknown0c[4];
	long element_index;
	byte unknown14[0x1c - 0x14];
	long object_index;
	short seat_index;
	byte flags;
	byte unknown23;
	short elapsed_ticks;
	byte unknown26[2];
	real near_radius;
	real far_radius;
	byte unknown30[0x34 - 0x30];
	point3f point;
};

/* The part of the state that starts at object_index. */
struct s_seat_selection
{
	long object_index;
	short seat_index;
	byte flags;
	byte path_failure_count;
	short unknown8;
	byte unknowna[2];
	real near_radius;
	real far_radius;
};

/* Gives the behavior a vehicle, with no seat chosen yet. */
static inline void slot_vehicle_select(s_slot *slot, long vehicle_index, real near_radius, real far_radius)
{
	s_seat_selection *selection = (s_seat_selection *)&((s_slot_4c *)slot)->object_index;

	selection->near_radius = near_radius;
	selection->seat_index = NONE;
	selection->far_radius = far_radius;
	selection->object_index = vehicle_index;
	selection->flags |= 0x29;
}

short __stdcall actor_behavior_vehicle_patrol_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_vehicle_area_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_vehicle_crouch_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_player_vehicle_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_vehicle_reentry_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_vehicle_seek_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_vehicle_enter_priority(long actor_index);
short __stdcall actor_behavior_vehicle_enter_evaluate(long actor_index, s_slot *slot, bool active);
long __stdcall actor_behavior_vehicle_enter_join(long actor_index, s_slot *slot);
void __stdcall actor_behavior_vehicle_enter_leave(long actor_index, s_slot *slot, s_slot_target_list *list);
bool __stdcall actor_behavior_vehicle_enter_move(long actor_index, s_slot *slot, long index);
short __stdcall actor_behavior_vehicle_enter_invite(long actor_index, long joint_index, long a, long b);
short __stdcall actor_behavior_patrol_priority(long actor_index);
void *actor_get_current_weapon_settings(long actor_index);
short __stdcall unit_get_seat_list(long object_index, s_object_seat *seats, short maximum_count);

/* The part of the character's settings for its weapon used here. */
struct s_character_weapon_1b9
{
	byte unknown00[0x10];
	real minimum_range;
};
short __stdcall actor_behavior_squad_area_priority(long actor_index);

/* A seat in a vehicle's tag (0xb0 bytes). The yaw limits are those of the gun that the seat controls. */
struct s_vehicle_seat_definition
{
	s_seat_definition_flags flags;
	byte unknown04[0x88 - 0x4];
	real minimum_yaw;
	real maximum_yaw;
	byte unknown90[0xb0 - 0x90];
};

/* The flags of a vehicle's tag. */
struct s_vehicle_tag_flags
{
	dword unknown0 : 11;
	dword supports_ai_driving : 1;
	dword unknown12 : 20;
};

/* The part of a vehicle's tag used here. The movement class 6 is a fixed gun. */
struct s_vehicle_tag_view
{
	byte unknown000[0xbc];
	byte unit_flags;
	byte unknownbd[0x1c8 - 0xbd];
	long seat_count;
	s_vehicle_seat_definition *seats;
	byte unknown1d0[0x1ec - 0x1d0];
	s_vehicle_tag_flags flags;
	short movement_class;
};

/* The team of a player. */
struct s_player_view
{
	byte unknown000[0xc0];
	char team;
	byte unknown0c1[0x21c - 0xc1];
};

point3f *object_get_world_position(long object_index, point3f *result);
real vector3f_normalize_get_length(vector3f *v);
real vector2f_signed_angle_between(vector2f const *a, vector2f const *b);

/* The joint state as this behavior uses it. object_index is the vehicle. With reserves_last_seat, the last
   free seat is left to a member with a powerful weapon. */
struct s_4c_element
{
	byte unknown00[0x7c];
	short participant_count;
	byte unknown7e[2];
	long object_index;
	bool suppresses_entry_callout;
	byte reserves_last_seat;
	bool is_scripted;
};

/* Gives back a seat that an actor reserved. */
inline void object_seat_unreserve(s_slot_object_view *object, long seat_index)
{
	if (seat_index >= 0 && seat_index < 32)
		object->reserved_seats &= ~(1 << seat_index);
}

/* The outermost vehicle that carries the vehicle, or the vehicle itself. NONE if the object is not a
   vehicle. */
// @retail 0x1b8c80
long vehicle_get_outermost(long object_index)
{
	long result = NONE;

	while (object_index != NONE)
	{
		s_slot_object_view *object = object_get(object_index);

		if (object->type != 1)
			break;
		result = object_index;
		object_index = object->parent_index;
	}
	return result;
}

// Finds the first seat that can steer, among the seats of the outermost vehicle and of the units attached to
// it. Returns its index and gives the object it belongs to; both are NONE if there is no such seat.
// @retail 0x1b8cc0
short vehicle_find_driver_seat(long object_index, long *seat_object_index)
{
	s_object_seat seats[0x40];
	short result = NONE;
	long seat_object = NONE;
	short count = 0;

	unit_collect_seats(vehicle_get_outermost(object_index), seats, &count, 0x40);
	for (short i = 0; i < count; i++)
	{
		if (TEST_FIELD_BIT(seats[i].definition->flags.can_steer))
		{
			result = i;
			seat_object = seats[i].object_index;
			break;
		}
	}
	if (seat_object_index)
		*seat_object_index = seat_object;
	return result;
}

// Returns the unit in the vehicle's driver seat, or NONE.
// @retail 0x1b8d40
long vehicle_get_steering_unit(long object_index)
{
	long result = NONE;
	long seat_object_index = NONE;
	long vehicle_index = vehicle_get_outermost(object_index);
	short seat_index = vehicle_find_driver_seat(vehicle_index, &seat_object_index);

	if (seat_object_index != NONE && seat_index != NONE)
		result = unit_seat_find_seated_child(seat_object_index, seat_index);
	return result;
}

// Tells whether the seat is blocked for the actor: kept free by a script, reserved by an actor, kept for a
// player who got out (unless the actor is an enemy of team 1), or the seat the actor itself has just left.
// @retail 0x1b8d80
bool actor_vehicle_seat_is_reserved(long actor_index, long object_index, short seat_index, bool ignore_reserved)
{
	s_actor_view *actor = actor_get(actor_index);
	s_object_header_view *header = object_header_get(object_index);

	if (header->type == 1)
	{
		s_slot_object_view *object = (s_slot_object_view *)header->object;

		if (seat_index >= 0 && seat_index < 32)
		{
			dword mask = 1 << seat_index;

			if (object->blocked_seats & mask)
				return true;
			if (!ignore_reserved && (object->reserved_seats & mask))
				return true;
		}
	}
	if (actor->team != NONE && !team_is_enemy(actor->team, 1))
	{
		for (short i = 0; i < MAXIMUM_AI_PLAYERS; i++)
		{
			s_ai_player *entry = &g_ai_player_records[i];

			if (entry->player_index != NONE && entry->unit_index == object_index && entry->reserved_seat_index == seat_index &&
				entry->seat_reservation_ticks > 0)
			{
				return true;
			}
		}
	}
	if (actor->seat_reentry_delay_ticks > 0 && actor->last_vehicle_index == object_index && actor->last_seat_index == seat_index)
		return true;
	return false;
}

// Tells whether the seat is empty, not reserved, and one the actor's unit may use.
// @retail 0x1b8eb0
bool actor_can_take_seat(long actor_index, long object_index, short seat_index, bool ignore_reserved)
{
	bool result = false;

	if (unit_seat_find_seated_child(object_index, seat_index) == NONE &&
		!actor_vehicle_seat_is_reserved(actor_index, object_index, seat_index, ignore_reserved))
	{
		s_actor_view *actor = actor_get(actor_index);

		if (actor->unit_index != NONE && unit_is_seat_compatible(actor->unit_index, object_index, seat_index))
			result = true;
	}
	return result;
}

/* Tells whether one of the vehicle's seats is free for the actor. Boarding seats do not count. False if an
   actor has reserved any seat, or if an enemy sits in one. */
// @retail 0x1b8f30
bool actor_vehicle_has_free_seat(long actor_index, long object_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	long last_object_index = NONE;
	s_object_seat seats[0x40];
	short count = unit_get_seat_list(object_index, seats, 0x40);

	for (short i = 0; i < count; i++)
	{
		s_seat_definition_flags *definition = &seats[i].definition->flags;

		if (seats[i].object_index != last_object_index)
		{
			s_slot_object_view *object = object_get(seats[i].object_index);

			if (object->type == 1 && object->reserved_seats)
			{
				result = false;
				break;
			}
			last_object_index = seats[i].object_index;
		}
		if (!TEST_FIELD_BIT(definition->is_boarding_seat))
		{
			long occupant = unit_seat_find_seated_child(seats[i].object_index, seats[i].seat_index);

			if (occupant != NONE)
			{
				s_slot_object_view *occupant_object = object_get(occupant);

				if (occupant_object->team != actor->team && game_is_team_hostile(occupant_object->team, actor->team))
				{
					result = false;
					break;
				}
			}
			else if (!actor_vehicle_seat_is_reserved(actor_index, seats[i].object_index, seats[i].seat_index, false) &&
				unit_is_seat_compatible(actor->unit_index, seats[i].object_index, seats[i].seat_index))
			{
				result = true;
			}
		}
	}
	return result;
}

/* False when an enemy of the actor sits in the vehicle. */
// @retail 0x1b90b0
bool vehicle_is_free_of_enemies(long actor_index, long object_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = true;

	for (long child_index = object_get(object_index)->first_child_index; child_index != NONE; )
	{
		s_slot_object_view *child = object_get(child_index);

		if (child->type == 0 && child->seat_index != NONE)
		{
			short team = 0;

			if (child->actor_index != NONE)
				team = actor_get(child->actor_index)->team;
			else if (child->player_index != NONE)
				team = ((s_player_view *)g_player_records->data)[child->player_index & 0xffff].team;
			result = !game_is_team_hostile(team, actor->team);
			if (!result)
				break;
		}
		child_index = child->next_object_index;
	}
	return result;
}

/* The player who rides in the vehicle, or NONE. rider_index receives that player's unit. */
// @retail 0x1b9190
long vehicle_find_player_rider(long object_index, long *rider_index)
{
	long result = NONE;
	s_slot_object_view *object = object_get(object_index);

	if (rider_index)
		*rider_index = NONE;
	for (long child_index = object->first_child_index; child_index != NONE; )
	{
		s_slot_object_view *child = object_get(child_index);

		if (child->type == 0 && child->player_index != NONE)
		{
			result = child->player_index;
			if (rider_index)
				*rider_index = child_index;
			break;
		}
		child_index = child->next_object_index;
	}
	return result;
}

/* The object's forward vector in world space. */
PRIVATE __forceinline void object_get_world_forward(long object_index, vector3f *world_forward)
{
	s_slot_object_view *object = object_get(object_index);

	if (object->parent_index == NONE)
		*world_forward = object->forward;
	else
		matrix_transform_vector(object_node_matrix(object_get(object->parent_index), object->parent_node), &object->forward, world_forward);
}

// Tells whether the prop lies within the yaw limits of the fixed gun's gunner seat. A gun with flag 1 in
// unit_flags has no limits. False for any other vehicle and for a gun mounted on something.
// @retail 0x1b9200
bool vehicle_gun_can_face_prop(long object_index, long prop_index)
{
	s_slot_object_view *object = object_get(object_index);
	s_vehicle_tag_view *tag = (s_vehicle_tag_view *)g_tag_instances[object->tag_index & 0xffff].bytes;
	bool result = false;

	if (prop_index != NONE && tag->movement_class == 6 && object->parent_index == NONE)
	{
		/* Both branches set the result to match the original's code. */
		if (tag->unit_flags & 1)
		{
			result = true;
		}
		else
		{
			s_vehicle_seat_definition *seat = NULL;

			result = true;
			for (short i = 0; i < tag->seat_count; i++)
			{
				if (TEST_FIELD_BIT(tag->seats[i].flags.controls_weapon))
					seat = &tag->seats[i];
			}
			if (seat)
			{
				s_prop_state_view *state = prop_node_state(prop_node_get(prop_index));
				point3f position;
				vector3f forward;

				object_get_world_position(object_index, &position);
				object_get_world_forward(object_index, &forward);
				forward.k = 0.0f;
				if (vector3f_normalize_get_length(&forward) > 0.0f)
				{
					vector3f direction;

					direction.i = state->position.x - position.x;
					direction.j = state->position.y - position.y;
					direction.k = 0.0f;
					if (vector3f_normalize_get_length(&direction) > g_math_real_zero)
					{
						real angle = vector2f_signed_angle_between((vector2f *)&forward, (vector2f *)&direction);

						if (angle <= seat->minimum_yaw || angle > seat->maximum_yaw)
							result = false;
					}
				}
			}
		}
	}
	return result;
}

// Tells whether an actor has a reason to drive: alert state 3 or more, or a player in its vehicle. The result
// is volatile to match the original's code.
// @retail 0x1b9420
bool actor_vehicle_should_drive(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool volatile result = false;

	if (actor->alert_state >= 3)
		return true;

	s_object_child_iterator iterator;

	unit_rider_iterator_begin(&iterator, actor->vehicle_index);
	if (unit_rider_iterator_next(&iterator))
	{
		do
		{
			if (object_get(iterator.child_index)->player_index != NONE)
				return true;
		} while (unit_rider_iterator_next(&iterator));
		return result;
	}
	return result;
}

// Starts to roam the squad's areas by vehicle (0x6d) if it has two or more and there is a reason to drive.
// @retail 0x1b94c0
short __stdcall actor_behavior_vehicle_patrol_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_vehicle_should_drive(actor_index) && actor_behavior_patrol_priority(actor_index) > 0)
		result = 0x6d;
	return result;
}

// Starts to drive to the squad's area (0x6b) if it has one and there is a reason to drive.
// @retail 0x1b9500
short __stdcall actor_behavior_vehicle_area_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_vehicle_should_drive(actor_index) && actor_behavior_squad_area_priority(actor_index) > 0)
		result = 0x6b;
	return result;
}

/* Makes a driver with a target crouch once its vehicle takes more damage than the character's entry for this
   vehicle allows. The driver crouches for at least the entry's minimum time and at most its maximum time, in
   seconds; in between it stops when the target is farther than the minimum range of its weapon. The trigger
   never starts a behavior. */
// @retail 0x1b9540
short __stdcall actor_behavior_vehicle_crouch_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *vehicle = object_get(actor->vehicle_index);
	s_tag_element *element = actor_get_character_vehicle_entry(actor_index, vehicle->tag_index);
	bool wanted = actor->is_crouching;

	if (element && actor->prop_index != NONE)
	{
		if (wanted)
		{
			real elapsed = (real)(g_game_time_globals->game_time - actor->vehicle_crouch_start_time) * g_game_time_globals->rate;

			if (element->minimum_crouch_time > elapsed)
			{
				wanted = true;
			}
			else if (elapsed > element->maximum_crouch_time)
			{
				wanted = false;
			}
			else
			{
				s_character_weapon_1b9 *weapon = (s_character_weapon_1b9 *)actor_get_current_weapon_settings(actor_index);

				if (weapon && prop_node_get(actor->prop_index)->distance > weapon->minimum_range)
					wanted = false;
			}
		}
		else if (vehicle->recent_body_damage > element->crouch_damage_threshold)
		{
			wanted = true;
			actor->vehicle_crouch_start_time = g_game_time_globals->game_time;
		}
	}
	else
	{
		wanted = false;
	}
	actor->should_crouch_while_moving = wanted;
	actor->should_crouch_at_rest = wanted;
	return g_actor_behavior_result_none;
}

// Returns priority three when the actor is invited into a vehicle and either has none, at a threat level
// below 10, or drives that very vehicle. An invitation from a script does not count.
// @retail 0x1b9fc0
short __stdcall actor_behavior_vehicle_enter_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->first_command_script_index == NONE)
	{
		s_slot_entry_iterator iterator;

		iterator.actor_index = actor_index;
		iterator.reference.block_or_type = 0x4c;
		iterator.reference.entry_index = NONE;
		while (joint_next_unexpired_invitation(&iterator))
		{
			s_4c_element *element = (s_4c_element *)element_502424_get(actor->memory[iterator.reference.entry_index].joint_index);

			if (!element->is_scripted)
			{
				if (actor->vehicle_index != NONE)
				{
					if (actor->is_driver && actor->vehicle_index == element->object_index)
						result = 3;
				}
				else if (actor->threat_level < 10)
				{
					result = 3;
				}
			}
		}
	}
	return result;
}

// Gives back the seat the actor reserved. The last member to leave gives back every seat of the vehicle. list
// is the joint state.
// @retail 0x1ba3f0
void __stdcall actor_behavior_vehicle_enter_leave(long actor_index, s_slot *slot, s_slot_target_list *list)
{
	s_slot_4c *state = (s_slot_4c *)slot;

	if (state->object_index != NONE && state->seat_index != NONE)
		object_seat_unreserve(object_get(state->object_index), state->seat_index);

	s_4c_element *element = (s_4c_element *)list;

	if (element->object_index != NONE && element->participant_count == 1)
	{
		short count = 0;
		s_object_seat seats[0x40];

		unit_collect_seats(element->object_index, seats, &count, 0x40);
		if (count > 0)
		{
			s_object_seat *seat = seats;
			long remaining_seats = (word)count;
			do
			{
				s_object_header_view *header = object_header_get(seat->object_index);

				if (header->type == 1)
					object_seat_unreserve((s_slot_object_view *)header->object, seat->seat_index);
				seat++;
			}
			while (--remaining_seats);
		}
	}
}

// Sets the aim of an actor on its way. Near the seat it faces the way it gets in; else it fires at its target
// from alert state 7 on; else it aims along its path. The call of slot_state_get and the order of the locals
// are written this way to match the original's code.
// @retail 0x1ba8c0
void __stdcall actor_behavior_vehicle_enter_control(long actor_index, s_slot *slot, s_slot_target_list *list)
{
	long absolute_index = actor_index & 0xffff;
	s_actor_view *actors = (s_actor_view *)g_actors->data;
	s_slot_4c *state = (s_slot_4c *)slot_state_get(slot);
	s_actor_view *actor = &actors[absolute_index];

	if (actor->vehicle_index == NONE)
	{
		if (state->flags & 4)
		{
			actor->aiming_direction_type = 4;
			actor->aiming_mode = 3;
			actor->aiming_target.point = state->point;
			actor->requests_precise_facing = true;
		}
		else if (actor->alert_state >= 7)
		{
			actor->aiming_mode = 3;
			actor->aiming_direction_type = 2;
			actor->wants_to_fire = true;
		}
		else if (actor->has_valid_path)
		{
			actor->aiming_mode = 2;
			actor->aiming_direction_type = 0;
		}
	}
	actor->requested_animation_mode = 0x6000086;
}

/* The part of a vehicle that actor_vehicle_is_in_reach reads. */
struct s_vehicle_reach_view
{
	byte unknown000[0x84];
	real up_z;
	vector3f velocity;
	byte unknown094[0xec - 0x94];
	real body_vitality;
	byte unknownf0[0x10a - 0xf0];
	word unknown10a_0 : 2;
	word body_depleted : 1;
	word unknown10a_3 : 13;
};

/* The squared distance between two points, summed in the order of the original's code. */
static inline real actor_vehicle_reach_distance_squared(point3f const *a, point3f const *b)
{
	vector3f v;
	v.i = b->x - a->x;
	v.j = b->y - a->y;
	v.k = b->z - a->z;
	real sum = v.k * v.k;
	sum += v.i * v.i;
	sum += v.j * v.j;
	return sum;
}

/* Tells whether the vehicle is fit to be entered and near enough. It must not be destroyed or tipped over
   (up_z below 0.5). Unless force is set, it must also have a vitality of 0.1 or more and be within the near
   or the far radius; with the far radius, its speed may be 0.5 at most. */
// @retail 0x1ba990
bool actor_vehicle_is_in_reach(long actor_index, long unit_index, bool force, real near_radius, real far_radius, bool use_near_radius)
{
	s_actor_view *actor = actor_get(actor_index);
	s_vehicle_reach_view *unit = (s_vehicle_reach_view *)object_get(unit_index);
	bool result = false;

	if (TEST_FIELD_BIT(unit->body_depleted))
	{
		result = false;
	}
	else if (force)
	{
		result = true;
	}
	else if (0.1f > unit->body_vitality)
	{
		result = false;
	}
	else
	{
		real radius = use_near_radius ? near_radius : far_radius;
		point3f position;

		object_get_world_position(unit_index, &position);
		if (actor_vehicle_reach_distance_squared(&actor->position, &position) < radius * radius)
		{
			result = true;
			if (!use_near_radius && length_sq3f(&unit->velocity) > 0.25f)
				result = false;
		}
	}
	if (0.5f > unit->up_z)
		return false;
	return result;
}

__declspec(noinline) bool vehicle_is_overturned(long object_index);
long actor_resolve_object_prop(long object_index, long actor_index, bool create);
bool __stdcall actor_notice_prop(long actor_index, long prop_ref_index, short unknown);

/* The unit of a player. */
struct s_player_unit_view
{
	byte unknown00[0x2c];
	long unit_index;
};

short actor_behavior_find_level(long owner_index, short type);
struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

/* The flags of a vehicle (+0x10a) and of its tag (+0x1ec) that the search for a vehicle tests. */
struct s_vehicle_object_flags
{
	word bit0 : 1;
	word bit1 : 1;
	word body_depleted : 1;
	word remaining : 13;
};

struct s_vehicle_definition_flags
{
	dword lower : 18;
	dword is_excluded_from_search : 1;
	dword upper : 13;
};

struct s_node_view;
void actor_prop_iterator_begin(long actor_index, s_iterator *iterator);
s_node_view *actor_advance_contact_walk(s_iterator *iterator);
bool actor_can_update_path_location(long actor_index);
long character_movement_settings_get(long character_index);
void __stdcall prop_update_path_location(long prop_index);
void path_source_assign_origin(s_path_source *source, s_path_node_position const *point, long node_index);

// Sends an actor that has a target to the best vehicle it perceives. The vehicle must belong to a squad, have
// a free seat and be reached by a path under 15 units that stays farther from the target than half the
// target's distance. The score, which must be below 10, is the distance times weights that favor the vehicles
// of the actor's own squad and count against fixed guns. A vehicle that lies on its side is turned upright
// first (0x5d).
// @retail 0x1b99d0
short __stdcall actor_behavior_vehicle_seek_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;
	if (!actor->avoids_vehicles && !actor->is_pursuing_aggressively && actor->can_update_path && actor->first_command_script_index == NONE &&
		actor_can_update_path_location(actor_index) && actor->prop_index != NONE)
	{
		long selected = NONE;
		real best_score = 10.0f;
		s_prop_node_view *base = prop_node_get(actor->prop_index);
		real range_low;
		real range_high;
		byte *properties = (byte *)character_movement_settings_get(actor->character_index);
		s_iterator iterator;
		actor_prop_iterator_begin(actor_index, &iterator);
		actor_update_path_location(actor_index);
		if (properties && actor->location.sector_index != NONE && actor->has_cached_location[0])
		{
			byte *buffer = ai_scratch_buffer_get();
			bool prepared = false;
			s_prop_node_view *node = (s_prop_node_view *)actor_advance_contact_walk(&iterator);
			while (node)
			{
				if (node->type == 4 && node->state >= 1 && node->state <= 2)
				{
					s_slot_object_view *vehicle = object_get(node->object_index);
					s_vehicle_tag_view *tag = (s_vehicle_tag_view *)g_tag_instances[vehicle->tag_index & 0xffff].bytes;
					if (!TEST_FIELD_BIT(((s_vehicle_object_flags *)((byte *)vehicle + 0x10a))->body_depleted) &&
						!TEST_FIELD_BIT(((s_vehicle_definition_flags *)((byte *)tag + 0x1ec))->is_excluded_from_search) &&
						vehicle->squad_index != NONE && actor_vehicle_has_free_seat(actor_index, node->object_index))
					{
						if (tag->movement_class != 6 || vehicle_gun_can_face_prop(node->object_index, actor->prop_index))
						{
							real ownership_weight = vehicle->squad_index == actor->squad_index ? 0.75f : 1.2f;
							real type_weight = tag->movement_class == 6 ? 1.5f : 1.0f;
							real state_weight = 1.0f;
							if (actor->alert_state >= 8)
								state_weight = 1.5f;
							else if (actor->alert_state < 6)
								state_weight = 0.75f;
							real score = node->distance * state_weight * type_weight * ownership_weight;
							if (score < best_score)
							{
								s_prop_state_view *state = prop_node_state(node);
								prop_update_path_location(iterator.index);
								if (*(long *)((byte *)state + 0x44) != NONE)
								{
									if (!prepared)
									{
										s_path_source source;
										s_path_settings settings;
										memset(&source, 0, sizeof(source));
										source.radius = *(real *)(properties + 4);
										source.can_cross_broken_surfaces = 1;
										source.object_index = NONE;
										source.ignored_object_index = NONE;
										source.link_penalty = 0.0f;
										path_source_assign_origin(&source, &actor->location.point, actor->location.sector_index);
										source.distance_limit_valid = true;
										source.distance_limit = 15.0f;
										source.attractor_settings[0] = 1;
										s_prop_state_view *base_state = prop_node_state(base);
										*(point3f *)((byte *)&source + 0x2c) = base_state->position;
										*(real *)((byte *)&source + 0x3c) = 1.0f;
										*(long *)((byte *)&source + 0x38) = base->object_index;
										*(real *)((byte *)&source + 0x40) = 0.0f;
										source.avoids_attractor = false;
										actor_build_path_settings(actor_index, &settings);
										path_search_initialize((s_path_search_state *)buffer, NULL, &settings, &source, 0);
										path_search_run(buffer);
										prepared = true;
									}
									real closest_distance;
									real path_distance;
									path_estimate_distance(buffer, *(long *)((byte *)state + 0x44), &state->location,
										&path_distance, (long)&closest_distance, 0);
									if (path_distance < 15.0f && closest_distance > base->distance * 0.5f)
									{
										best_score = score;
										selected = node->object_index;
										range_low = ownership_weight * 13.0f;
										range_high = ownership_weight * 16.0f;
									}
								}
							}
						}
					}
				}
				node = (s_prop_node_view *)actor_advance_contact_walk(&iterator);
			}
			if (selected != NONE)
			{
				if (vehicle_is_overturned(selected))
				{
					byte *output = (byte *)slot;
					*(word *)(output + 0x1c) |= 1;
					*(long *)(output + 0x20) = selected;
					result = 0x5d;
				}
				else
				{
					slot_vehicle_select(slot, selected, range_low, range_high);
					result = 0x4c;
				}
			}
			ai_scratch_buffer_release(buffer);
		}
	}
	return result;
}

// Sends the actor to a friendly player's vehicle that is near and has a free seat, unless it is on its way
// there already. Near means within 12 units, or 24 for a vehicle of the actor's own squad.
// @retail 0x1b9640
short __stdcall actor_behavior_player_vehicle_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (!actor->avoids_vehicles && !actor->is_pursuing_aggressively && actor->first_command_script_index == NONE)
	{
		long vehicle_index = NONE;
		real near_radius = FLT_MAX;
		real far_radius = FLT_MAX;
		s_data_datum_iterator iterator;

		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (data_datum_iterator_next(&iterator))
		{
			s_player_unit_view *player = (s_player_unit_view *)iterator.datum;

			if (player->unit_index != NONE)
			{
				s_slot_object_view *unit = object_get(player->unit_index);

				if (unit->seat_index != NONE && !game_is_team_hostile(unit->team, actor->team))
				{
					long outermost_index = vehicle_get_outermost(unit->parent_index);
					s_slot_object_view *vehicle = (s_slot_object_view *)object_try_get(outermost_index, 2);

					if (vehicle && actor_vehicle_has_free_seat(actor_index, outermost_index))
					{
						real scale = vehicle->squad_index == actor->squad_index ? 2.0f : 1.0f;
						real near_distance = 10.0f;
						real far_distance = 12.0f;

						if (actor_vehicle_is_in_reach(actor_index, outermost_index, false, scale * near_distance, scale * far_distance, false))
						{
							vehicle_index = outermost_index;
							near_radius = near_distance;
							far_radius = far_distance;
						}
					}
				}
			}
		}

		if (vehicle_index != NONE)
		{
			long prop_index = actor_resolve_object_prop(vehicle_index, actor_index, true);
			short slot_index;

			if (prop_index != NONE && prop_node_get(prop_index)->state < 1)
				actor_notice_prop(actor_index, prop_index, 3);
			slot_index = actor_behavior_find_level(actor_index, 0x4c);
			bool already_assigned = slot_index != NONE && vehicle_get_outermost(((s_slot_4c *)&actor->slots[slot_index])->object_index) == vehicle_index;
			if (!already_assigned)
			{
				slot_vehicle_select(slot, vehicle_index, near_radius, far_radius);
				result = 0x4c;
			}
		}
	}
	return result;
}

/* Sends the actor back to the vehicle it left when that was overturned, once the vehicle stands upright on
   the ground again and is within 24 units. */
// @retail 0x1b9890
short __stdcall actor_behavior_vehicle_reentry_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (!actor->avoids_vehicles && !actor->is_pursuing_aggressively && actor->first_command_script_index == NONE)
	{
		long vehicle_index = actor->last_vehicle_index;

		if (vehicle_index != NONE && actor->was_vehicle_overturned && !vehicle_is_overturned(vehicle_index) &&
			object_get(vehicle_index)->contact_ticks > 0 &&
			actor_vehicle_is_in_reach(actor_index, vehicle_index, false, 20.0f, 24.0f, false))
		{
			long prop_index = actor_resolve_object_prop(actor->last_vehicle_index, actor_index, true);

			if (prop_index != NONE && prop_node_get(prop_index)->state < 1)
				actor_notice_prop(actor_index, prop_index, 3);
			slot_vehicle_select(slot, actor->last_vehicle_index, 20.0f, 24.0f);
			result = 0x4c;
		}
	}
	return result;
}

/* Invites the other actors of the clump if the vehicle has more than one seat: those on foot and the one who
   drives that vehicle. The nearer an actor, the higher its score. Returns how many were added; a and b are
   not used. */
// @retail 0x1bb3a0
short __stdcall actor_behavior_vehicle_enter_invite(long actor_index, long joint_index, long a, long b)
{
	long count = 0;
	short free_count = 0;
	s_actor_view *actor = actor_get(actor_index);
	s_4c_element *element = (s_4c_element *)element_502424_get(joint_index);
	point3f position;

	{
		short seat_count = 0;
		s_object_seat seats[0x40];

		unit_collect_seats(element->object_index, seats, &seat_count, 0x40);
		for (short i = 0; i < seat_count; i++)
		{
			if (!TEST_FIELD_BIT(seats[i].definition->flags.is_boarding_seat))
				free_count++;
		}
	}
	object_get_world_position(element->object_index, &position);
	if (free_count > 1 && actor->clump_object_index != NONE)
	{
		s_clump_member_iterator iterator;
		s_actor_view *other;

		iterator.next_index = element_502420_get(actor->clump_object_index)->first_actor_index;
		iterator.index = NONE;
		while ((other = element_502420_member_next(&iterator)) != 0)
		{
			long other_index = iterator.index;

			if (actor != other &&
				(other->vehicle_index == NONE || other->vehicle_index == element->object_index && other->is_driver))
			{
				vector3f delta;

				vector3d_from_points3d(&position, &other->position, &delta);
				if (joint_add_candidate(joint_index, other_index, 3, (real)(1.0 / (length_sq3f(&delta) + 0.1f))))
					count++;
			}
		}
	}
	return (short)count;
}

// Clears the vehicle from the state and the joint when the object in either of them is deleted.
// @retail 0x1bb530
void __stdcall actor_behavior_vehicle_enter_release(long actor_index, s_slot *slot, long index)
{
	s_slot_4c *state = (s_slot_4c *)slot;
	s_actor_joint_state *element = element_502424_get(state->element_index);

	if (state->object_index == index || element->target.object_or_leader_index == index)
	{
		state->object_index = NONE;
		element->target.object_or_leader_index = NONE;
	}
}

// Any alert state, driving.
s_slot_handler_0 g_actor_behavior_vehicle_patrol =
{
	0x5f, 0, 0xbff, -2, 0, actor_behavior_vehicle_patrol_trigger
};

// Any alert state, driving.
s_slot_handler_0 g_actor_behavior_vehicle_area =
{
	0x60, 0, 0xbff, -2, 0, actor_behavior_vehicle_area_trigger
};

// Alert states 1 to 9, driving. The handler gets this mask at startup, as in the original.
long g_actor_behavior_vehicle_crouch_trigger_mask = 0xbfe;

s_slot_handler_0 g_actor_behavior_vehicle_crouch =
{
	0x5e, 0, 0, -2, 0, actor_behavior_vehicle_crouch_trigger
};
static c_slot_mask_initializer actor_vehicle_crouch_initialize_mask(g_actor_behavior_vehicle_crouch.mask, g_actor_behavior_vehicle_crouch_trigger_mask);

// Alert states 1 to 9, on foot. The next two handlers get this mask at startup, as in the original.
long g_actor_behavior_vehicle_entry_trigger_mask = 0x7fe;

s_slot_handler_0 g_actor_behavior_player_vehicle =
{
	0x4d, 0, 0, -2, 0, actor_behavior_player_vehicle_trigger
};
static c_slot_mask_initializer actor_player_vehicle_initialize_mask(g_actor_behavior_player_vehicle.mask, g_actor_behavior_vehicle_entry_trigger_mask);

s_slot_handler_0 g_actor_behavior_vehicle_reentry =
{
	0x4e, 0, 0, -2, 0, actor_behavior_vehicle_reentry_trigger
};
static c_slot_mask_initializer actor_vehicle_reentry_initialize_mask(g_actor_behavior_vehicle_reentry.mask, g_actor_behavior_vehicle_entry_trigger_mask);

// Alert states 1 to 9, on foot. The handler gets this mask at startup, as in the original.
long g_actor_behavior_vehicle_seek_trigger_mask = 0x7fe;

s_slot_handler_0 g_actor_behavior_vehicle_seek =
{
	0x4f, 0, 0, -2, 0, actor_behavior_vehicle_seek_trigger
};
static c_slot_mask_initializer actor_vehicle_seek_initialize_mask(g_actor_behavior_vehicle_seek.mask, g_actor_behavior_vehicle_seek_trigger_mask);

// Alert states 1 to 9, on foot or in any seat. The handler gets this mask at startup, as in the original.
long g_actor_behavior_vehicle_enter_mask = 0x1ffe;

// One to ten actors take part. An invitation stays open for 1.5 seconds.
s_slot_handler_2x_6c g_actor_behavior_vehicle_enter =
{
	{
		{
			0x4c, 2, 0, -2, 0,
			actor_behavior_vehicle_enter_priority, actor_behavior_vehicle_enter_evaluate, joint_initiate, joint_leave, 1, {0},
			0, 0, actor_behavior_vehicle_enter_release, 0, 0, 0, 1
		},
		(t_slot_proc)joint_update, joint_activate, joint_deactivate
	},
	(t_slot_proc)actor_behavior_vehicle_enter_join, (t_slot_release)actor_behavior_vehicle_enter_leave, (t_slot_release)actor_behavior_vehicle_enter_move, slot_release_nothing, actor_behavior_vehicle_enter_control, (t_slot_proc4)actor_behavior_vehicle_enter_invite,
	1, 10, 1.5f
};
static c_slot_mask_initializer actor_vehicle_enter_initialize_mask(g_actor_behavior_vehicle_enter.base.head.mask, g_actor_behavior_vehicle_enter_mask);

/* Ends the behavior when the vehicle is gone, after ten seconds, or once the actor sits in a vehicle. A
   driver whose joint has other members goes on, so that they can get in. An actor in such a joint also asks
   to speak (line 0x39), unless the joint suppresses that. */
// @retail 0x1ba4e0
short __stdcall actor_behavior_vehicle_enter_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_continue;
	s_actor_view *actor = actor_get(actor_index);
	s_slot_4c *state = (s_slot_4c *)slot;
	s_4c_element *element = (s_4c_element *)element_502424_get(state->element_index);

	state->elapsed_ticks++;
	if (element->object_index == NONE || state->object_index == NONE ||
		state->elapsed_ticks > real_to_long(g_game_time_globals->ticks_per_second * 10.0f))
	{
		result = g_actor_behavior_result_none;
	}
	else if (actor->vehicle_index != NONE)
	{
		result = g_actor_behavior_result_none;
		if (element->participant_count > 1)
		{
			if (actor->is_driver)
				result = g_actor_behavior_result_continue;
			if (!element->suppresses_entry_callout)
				ai_dialogue_request_actor_line(0x39, actor_index, NULL, NONE, NONE);
		}
	}
	return result;
}

long __stdcall unit_choose_seat_entry_animation(long unit_index, short seat_index, long vehicle_index, long marker_position, long position);
bool unit_seat_steers(long unit_index, short seat_index);
bool unit_seat_controls_weapon(long unit_index, short seat_index);
real normalize2d(point2f *vector);

/* The distance between two points on the ground plane. */
static inline real distance2d(point2f const *a, point2f const *b)
{
	point2f offset;

	vector2d_from_points2d(b, a, &offset);
	return magnitude2d((vector2f const *)&offset);
}

/* How an actor stands to a seat: the point where it gets in, the direction in which it does, the score of the
   seat, and three tests. close means within 0.4 units, facing that the actor faces that direction with a
   cosine above 0.6, and approaching within 1.1 units with a cosine above 0. */
struct s_seat_approach_result
{
	point3f point;
	vector3f direction;
	real score;
	bool close;
	bool facing;
	bool approaching;
};

/* Rates a seat; false if the actor cannot take it. The distance runs over the ground to the point of entry or
   to the seat, whichever is nearer; with vertical it is the full distance to the point of entry. The score is
   10 / (distance + 1), plus 200 for a seat that controls a weapon, plus 50 for the driver's seat of a vehicle
   that the ai can drive. ignore_bonus leaves out the 50. */
// @retail 0x1baae0
bool actor_score_seat_approach(long actor_index, long object_index, short seat_index, bool ignore_bonus,
	bool ignore_reserved, bool vertical, s_seat_approach_result *out)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	if (actor_can_take_seat(actor_index, object_index, seat_index, ignore_reserved))
	{
		point3f marker;
		point3f position;
		if (unit_choose_seat_entry_animation(actor->unit_index, seat_index, object_index, (long)&marker, (long)&position) != NONE)
		{
			real bonus = 0.0f;
			vector3f direction;
			direction.i = marker.x - position.x;
			direction.j = marker.y - position.y;
			direction.k = 0.0f;
			if (normalize2d((point2f *)&direction) == 0.0f)
				direction = actor->forward;
			real distance;
			if (vertical)
			{
				vector3f offset;
				vector3d_from_points3d(&actor->position, &position, &offset);
				distance = sqrtf(length_sq3f(&offset));
			}
			else
			{
				distance = distance2d((point2f const *)&position, (point2f const *)&actor->position) >
					distance2d((point2f const *)&marker, (point2f const *)&actor->position) ?
					distance2d((point2f const *)&marker, (point2f const *)&actor->position) :
					distance2d((point2f const *)&position, (point2f const *)&actor->position);
			}
			s_slot_object_view *object = object_get(object_index);
			if (object->type == 1 && !ignore_bonus && unit_seat_steers(object_index, seat_index) &&
					TEST_FIELD_BIT(((s_vehicle_tag_view *)g_tag_instances[object->tag_index & 0xffff].bytes)->flags.supports_ai_driving))
				bonus = 50.0f;
			real dot = actor->forward.i * direction.i + actor->forward.j * direction.j;
			bool close = distance < 0.4f;
			bool facing = dot > 0.6f;
			bool approaching = distance < 1.1f && dot > 0.0f;
			real score = 10.0f / (distance + 1.0f) + bonus;
			if (unit_seat_controls_weapon(object_index, seat_index))
				score += 200.0f;
			if (out)
			{
				out->point = position;
				out->direction = direction;
				out->score = score;
				out->close = close;
				out->facing = facing;
				out->approaching = approaching;
			}
			result = true;
		}
	}
	return result;
}

// Returns the seat with the best score among those the actor can take, or the one it already sits in.
// Boarding seats do not count. With reject_single the result is NONE if only one seat is left.
// @retail 0x1bb1d0
short actor_choose_vehicle_seat(long actor_index, long object_index, s_object_seat const *seats,
    short count, bool reject_single, long *chosen_object, s_seat_approach_result *out)
{
    s_actor_view *actor = actor_get(actor_index);
    short result = NONE;
    if (actor->vehicle_index != NONE)
    {
        if (actor->vehicle_index == object_index && actor->unit_index != NONE)
        {
            s_slot_object_view *unit = object_get(actor->unit_index);
            if (chosen_object)
                *chosen_object = unit->parent_index;
            result = unit->seat_index;
            if (out)
            {
                out->facing = true;
                out->approaching = true;
                out->direction = actor->forward;
                out->point = actor->position;
                out->score = 1.0f;
                out->close = true;
            }
        }
    }
    else
    {
        long best_object = NONE;
        real best_score = 0.0f;
        short eligible = 0;
        s_seat_approach_result best;
        for (short i = 0; i < count; i++)
        {
            s_object_seat const *seat = &seats[i];
            if (!TEST_FIELD_BIT(seat->definition->flags.is_boarding_seat))
            {
                s_seat_approach_result approach;
                short seat_index = seat->seat_index;
                if (actor_score_seat_approach(actor_index, seat->object_index, seat_index, false, false, false, &approach))
                {
                    eligible++;
                    if (approach.score > best_score)
                    {
                        best_object = seat->object_index;
                        result = (short)seat_index;
                        best = approach;
                        best_score = approach.score;
                    }
                }
            }
        }
        if (reject_single && eligible == 1)
            result = NONE;
        else if (result != NONE)
        {
            if (chosen_object)
                *chosen_object = best_object;
            if (out)
                *out = best;
        }
    }
    return result;
}

bool actor_has_powerful_weapon(long actor_index);
bool actor_can_fire(long actor_index);
short __stdcall unit_get_seat_list(long object_index, s_object_seat *seats, short maximum_count);

// Checks that the chosen seat can still be taken. If not, gives it back and chooses another, provided flag 8
// allows that. Without reserved, a reserved seat counts as free, since the actor reserved it itself.
// @retail 0x1b9e70
bool actor_update_seat_selection(long actor_index, s_seat_selection *selection, bool reserved,
    s_4c_element const *element, s_seat_approach_result *out)
{
    bool result = false;
    bool search = false;
    if (selection->seat_index != NONE)
    {
        if (actor_score_seat_approach(actor_index, selection->object_index, selection->seat_index, false, !reserved, false, out))
            result = true;
        else
        {
            long seat_index = selection->seat_index;
            object_seat_unreserve(object_get(selection->object_index), seat_index);
            search = ((selection->flags >> 3) & 1) != 0;
            selection->seat_index = NONE;
            selection->object_index = NONE;
        }
    }
    else
        search = true;
    if (selection->seat_index == NONE && search)
    {
        s_object_seat seats[0x40];
        short count = unit_get_seat_list(element->object_index, seats, 0x40);
        long object_index;
        bool reject_single = element->reserves_last_seat && (!actor_has_powerful_weapon(actor_index) || !actor_can_fire(actor_index));
        selection->seat_index = actor_choose_vehicle_seat(actor_index, element->object_index, seats, count,
            reject_single, &object_index, out);
        if (selection->seat_index != NONE && object_index != NONE)
        {
            selection->object_index = object_index;
            return true;
        }
    }
    return result;
}

long object_get_controlling_parent(long object_index);
bool __stdcall vehicle_set_seat_reservation(long vehicle_index, long bit, bool set);
void joint_remove_participant(s_joint_behavior_state *behavior);
void actor_reset_movement_goal(long actor_index);

// Accepts an invitation into the given vehicle, or any if none is given, or else starts a joint. Then
// reserves a seat and calls it out (0x65 for the driver's, 0x67 for a gun, 0x68 for another). An invitation
// from a script is only for an actor whose entry is forced. An actor with a powerful weapon chooses its seat
// later and keeps the others from taking the last one. Returns the index of the joint state, or NONE.
// @retail 0x1ba090
long __stdcall actor_behavior_vehicle_enter_join(long actor_index, s_slot *slot)
{
    s_actor_view *actor = actor_get(actor_index);
    s_slot_object_view *unit = object_get(actor->unit_index);
    s_slot_4c *state = (s_slot_4c *)slot;
    s_seat_selection *selection = (s_seat_selection *)&state->object_index;
    long result = NONE;
    if (unit->parent_index == NONE)
    {
        long joint_index = NONE;
        s_slot_entry_iterator iterator;
        iterator.actor_index = actor_index;
        iterator.reference.block_or_type = 0x4c;
        iterator.reference.entry_index = NONE;
        s_slot_memory_entry *entry;
        while ((entry = joint_next_unexpired_invitation(&iterator)) != NULL)
        {
            s_4c_element *element = (s_4c_element *)element_502424_get(entry->joint_index);
            bool accept = (selection->flags & 0x20) && object_get_controlling_parent(element->object_index) == object_get_controlling_parent(selection->object_index);
            if (element->is_scripted)
            {
                if (!(selection->flags & 0x40))
                    accept = false;
            }
            else if (!(selection->flags & 0x20))
                accept = true;
            if (accept)
            {
                if (joint_accept_invitation(actor_index, iterator.reference.entry_index, (s_joint_behavior_state *)slot))
                {
                    joint_index = entry->joint_index;
                    break;
                }
            }
            else
                joint_decline(actor_index, iterator.reference.entry_index);
        }
        if (joint_index == NONE)
        {
            long element_index = joint_create(actor_index);
            if (element_index != NONE)
            {
                *((bool *)slot + 0xc) = true;
                state->element_index = element_index;
            }
            joint_index = element_index;
        }
        if (joint_index != NONE)
        {
            s_4c_element *element = (s_4c_element *)element_502424_get(joint_index);
            if (*((bool *)slot + 0xc))
            {
                if (selection->flags & 0x20)
                {
                    element->object_index = vehicle_get_outermost(selection->object_index);
                    element->is_scripted = ((selection->flags >> 6) & 1) != 0;
                    if (actor->vehicle_index == selection->object_index)
                        selection->seat_index = object_get(actor->unit_index)->seat_index;
                }
            }
            else if (!(selection->flags & 0x20))
                slot_vehicle_select(slot, element->object_index, 11.0f, 14.0f);
            if (!(selection->flags & 0x20) || selection->object_index == NONE || element->object_index == NONE ||
                !actor_vehicle_is_in_reach(actor_index, selection->object_index, ((selection->flags >> 6) & 1) != 0, selection->near_radius, selection->far_radius, false))
                goto failed;
            if (actor_has_powerful_weapon(actor_index) && actor_can_fire(actor_index))
            {
                selection->seat_index = NONE;
                element->reserves_last_seat = true;
            }
            else
            {
                if (!actor_update_seat_selection(actor_index, selection, true, element, 0) || selection->object_index == NONE || selection->seat_index == NONE)
                    goto failed;
                s_vehicle_tag_view *definition = (s_vehicle_tag_view *)g_tag_instances[object_get(selection->object_index)->tag_index & 0xffff].bytes;
                s_vehicle_seat_definition *seat = &definition->seats[selection->seat_index];
                if (actor->vehicle_index == NONE)
                {
                    if (TEST_FIELD_BIT(seat->flags.can_steer)) ai_dialogue_request_actor_line(0x65, actor_index, 0, selection->object_index, NONE);
                    else if (TEST_FIELD_BIT(seat->flags.controls_weapon)) ai_dialogue_request_actor_line(0x67, actor_index, 0, selection->object_index, NONE);
                    else ai_dialogue_request_actor_line(0x68, actor_index, 0, selection->object_index, NONE);
                    vehicle_set_seat_reservation(selection->object_index, selection->seat_index, true);
                }
            }
            actor_reset_movement_goal(actor_index);
            state->elapsed_ticks = 0;
        }
        result = joint_index;
        goto done;
failed:
        result = joint_index;
        if (joint_index != NONE)
        {
            joint_remove_participant((s_joint_behavior_state *)slot);
            result = NONE;
        }
    }
done:
    return result;
}

#include "unit_requests.h"
/* Walks the units attached to an object. */
struct s_unit_child_iterator
{
    long object_index;
    long unit_index;
    short seat_index;
    long next_index;
};
struct s_damage_object;
s_damage_object *attached_unit_iterator_next(s_unit_child_iterator *iterator);
void actor_reassign_squad_membership(long actor_index, short squad_index);
void squad_assign_vehicle(long squad_index, long object_index);

// Sorts out the squads when an actor has got into a vehicle. The actor joins the vehicle's squad if that is
// friendly. If not, a driver claims the vehicle for its own squad. A passenger gets out again (request 0x1d)
// if the vehicle has a hostile squad and leaves its own squad if the vehicle has none, but neither when
// nobody drives or a friendly player does. A driver also sends hostile riders out and takes the others into
// its squad. The actor's record keeps the squad it came from at +0x28.
// @retail 0x1bb570
void __stdcall ai_actor_vehicle_entered(long vehicle_index, long actor_index)
{
    if (g_ai_shared_state->active)
    {
        s_actor_view *actor = actor_get(actor_index);
        bool driver = *(long *)((byte *)object_get(vehicle_index) + 0x248) == actor->unit_index;
        if (*((bool *)actor + 0x3c))
            *((bool *)actor + 0x3c) = false;
        else if (actor->squad_index != NONE)
            *(long *)((byte *)actor + 0x28) = actor->squad_index;
        long root_vehicle = vehicle_index;
        long root_index = object_get_controlling_parent(root_vehicle);
        if (g_object_headers->data[(root_index & 0xffff) * 12 + 3] == 1)
            root_vehicle = root_index;
        byte *vehicle = (byte *)object_get(root_vehicle);
        if (actor->squad_index != *(long *)(vehicle + 0x3a0))
        {
            if (!driver && *(long *)(vehicle + 0x248) == NONE)
                goto event;
            byte *squad = NULL;
            if (*(long *)(vehicle + 0x3a0) != NONE)
                squad = g_squads->data + (*(long *)(vehicle + 0x3a0) & 0xffff) * 0x98;
            if (squad && !game_is_team_hostile(*(signed char *)(squad + 0x76), actor->team))
                actor_reassign_squad_membership(actor_index, *(word *)(vehicle + 0x3a0));
            else if (driver)
            {
                if (actor->squad_index == NONE && *(long *)((byte *)actor + 0x28) != NONE)
                    actor_reassign_squad_membership(actor_index, *(word *)((byte *)actor + 0x28));
                if (actor->squad_index != NONE)
                    squad_assign_vehicle(actor->squad_index, root_vehicle);
            }
            else
            {
                byte *vehicle_operator = (byte *)object_get(*(long *)(vehicle + 0x248));
                if (*(long *)(vehicle_operator + 0x13c) != NONE && !team_is_enemy(actor->team, 1))
                    goto event;
                if (!squad)
                    actor_reassign_squad_membership(actor_index, NONE);
                else
                {
                    s_slot_object_view *unit = object_get(actor->unit_index);
                    s_vehicle_tag_view *definition = (s_vehicle_tag_view *)g_tag_instances[object_get(*(long *)((byte *)unit + 0x14))->tag_index & 0xffff].bytes;
                    if (!TEST_FIELD_BIT(definition->seats[unit->seat_index].flags.is_boarding_seat))
                    {
                        unit_request_by_type(actor->unit_index, 0x1d);
                        goto done;
                    }
                }
                goto event;
            }
        }
        if (driver)
        {
            s_object_seat seats[0x40];
            long previous = NONE;
            short seat_count = unit_get_seat_list(root_vehicle, seats, 0x40);
            for (short i = 0; i < seat_count; ++i)
            {
                if (seats[i].object_index != previous)
                {
                    previous = seats[i].object_index;
                    s_unit_child_iterator iterator;
                    iterator.object_index = previous;
                    iterator.unit_index = NONE;
                    iterator.seat_index = NONE;
                    iterator.next_index = *(long *)((byte *)object_get(previous) + 0x10);
                    byte *unit;
                    while ((unit = (byte *)attached_unit_iterator_next(&iterator)) != NULL)
                    {
                        if (*(long *)(unit + 0x12c) != NONE && *(long *)(unit + 0x12c) != actor_index && *(short *)(unit + 0x1fc) != NONE)
                        {
                            s_actor_view *other = actor_get(*(long *)(unit + 0x12c));
                            if (game_is_team_hostile(other->team, actor->team))
                                unit_request_by_type(iterator.unit_index, 0x1d);
                            else if (other->squad_index != actor->squad_index)
                                actor_reassign_squad_membership(*(long *)(unit + 0x12c), (word)actor->squad_index);
                        }
                    }
                }
            }
        }
event:
        {
            s_slot_object_view *unit = object_get(actor->unit_index);
            if (unit->seat_index != NONE)
            {
                /* This is the tag of the whole vehicle, even if the seat is on an attached unit. */
                s_vehicle_tag_view *definition = (s_vehicle_tag_view *)g_tag_instances[*(long *)vehicle & 0xffff].bytes;
                if (!TEST_FIELD_BIT(definition->seats[unit->seat_index].flags.is_boarding_seat))
                    ai_dialogue_request_actor_line(0x66, actor_index, 0, root_vehicle, NONE);
            }
        }
done:
        actor->last_vehicle_index = NONE;
        actor->last_seat_index = NONE;
        *(short *)actor->vehicle_memory_ticks = NONE;
        actor->was_vehicle_overturned = false;
        *(short *)((byte *)actor + 0x2f4) = (short)real_to_long((real)g_game_time_globals->ticks_per_second * 10.0f);
        actor = actor_get(actor_index);
        *((bool *)actor + 0x5d4) = false;
        *(dword *)((byte *)actor + 0x810) &= ~1;
    }
}

struct joint_state;
long joint_count_invited_participants(joint_state const *joint);
bool __stdcall vehicle_find_approach_point(long actor_index, long object_index, point3f const *point,
    s_path_node_position *out_point, long *out_sector_index, bool uses_point_directly, bool *is_detour);
real actor_get_remaining_path_length(long actor_index);
bool actor_is_following_path(long actor_index);

// Walks the actor to its seat and asks its unit to get in (request 0x1c) once it is close and faces the way
// in, or has been approaching for a second. The actor waits while invitations are open. The result is false
// when it is stuck, the vehicle is out of reach or holds an enemy, no seat is left, or it has failed to find
// a path more than 5 times (50 for a forced entry). index is the address of the joint state.
// @retail 0x1ba5c0
bool __stdcall actor_behavior_vehicle_enter_move(long actor_index, s_slot *slot, long index)
{
    s_actor_view *actor = actor_get(actor_index);
    s_seat_selection *selection = (s_seat_selection *)((byte *)slot + 0x1c);
    s_4c_element *element = (s_4c_element *)index;
    volatile bool result = true;
    if (selection->object_index == NONE || element->object_index == NONE)
    {
        result = false;
        return result;
    }
    if (actor->vehicle_index != NONE || (selection->flags & 2))
        return result;
    if (*(short *)((byte *)element + 2) <= 0 &&
        (short)joint_count_invited_participants((joint_state *)element) != 0)
        return result;
    if (*((byte *)actor + 0x5d8) || !vehicle_is_free_of_enemies(actor_index, element->object_index) ||
        !actor_vehicle_is_in_reach(actor_index, element->object_index, !(selection->flags & 1),
            ((s_slot_4c *)((byte *)selection - 0x1c))->near_radius, ((s_slot_4c *)((byte *)selection - 0x1c))->far_radius, true))
    {
        result = false;
        return result;
    }
    s_seat_approach_result approach;
    if (!actor_update_seat_selection(actor_index, selection, false, element, &approach))
    {
        result = false;
        return result;
    }
    vehicle_set_seat_reservation(selection->object_index, selection->seat_index, true);
    ((s_slot_4c *)((byte *)selection - 0x1c))->point = *(point3f *)&approach.direction;
    if (approach.approaching)
    {
        ++*(short *)((byte *)((s_slot_4c *)((byte *)selection - 0x1c)) + 0x30);
        if ((real)*(short *)((byte *)((s_slot_4c *)((byte *)selection - 0x1c)) + 0x30) * g_game_time_globals->rate >= 1.0f)
            goto submit_request;
    }
    else
        *(short *)((byte *)((s_slot_4c *)((byte *)selection - 0x1c)) + 0x30) = 0;
    if (approach.close && approach.facing)
    {
submit_request:
        s_unit_request request;
        request.type = 0x1c;
        request.vehicle_entry.object_index = selection->object_index;
        request.vehicle_entry.seat_index = selection->seat_index;
        request.vehicle_entry.skips_entry_animation = false;
        request.vehicle_entry.forces_seat_entry = false;
        result = unit_request_dispatch(actor->unit_index, &request);
    }
    else if (approach.close)
        actor_reset_movement_goal(actor_index);
    else if (actor->can_update_path)
    {
        s_path_node_position approach_point;
        long approach_sector_index;
        bool is_detour;
        bool has_goal;
        if (!vehicle_find_approach_point(actor_index, selection->object_index, &approach.point,
            &approach_point, &approach_sector_index, false, &is_detour))
            goto reset_attempts;
        has_goal = actor_set_point_goal(actor_index, &approach_point, approach_sector_index,
            is_detour ? NONE : selection->object_index, false);
        result = has_goal;
        if (has_goal)
        {
reset_attempts:
            selection->path_failure_count = 0;
        }
        else
        {
            ++selection->path_failure_count;
            short maximum_failures = (selection->flags & 1) ? 5 : 50;
            if ((short)selection->path_failure_count > maximum_failures)
            {
                result = false;
                actor_get(actor_index)->can_update_path = false;
            }
            else
                result = true;
        }
    }
    bool is_near_seat;
    if (actor_is_following_path(actor_index))
    {
        is_near_seat = 1.0f > actor_get_remaining_path_length(actor_index);
        if (is_near_seat)
            selection->flags |= 4;
        else
            selection->flags &= ~4;
        return result;
    }
    else
    {
        vector3f offset;
        vector3d_from_points3d(&actor->position, &approach.point, &offset);
        real square = offset.k * offset.k;
        square += offset.i * offset.i;
        square += offset.j * offset.j;
        is_near_seat = 1.0f > square;
    }
    if (is_near_seat)
        selection->flags |= 4;
    else
        selection->flags &= ~4;
    return result;
}
