// @flags /O2 /arch:SSE /Gr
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

/* the slot tests 0x5f, 0x60, 0x5e, 0x4d, 0x4e and 0x4f, and slot type 0x4c */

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

/* takes a vehicle as the slot's selected object, no seat yet, between the two radii */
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

/* how the actor's character uses its weapon (unit_weapon_views.h) */
struct s_character_weapon_1b9
{
	byte unknown00[0x10];
	real minimum_range;
};
short __stdcall actor_behavior_squad_area_priority(long actor_index);

/* a seat of a vehicle's tag (0xb0 bytes) */
struct s_vehicle_seat_definition
{
	s_seat_definition_flags flags;
	byte unknown04[0x88 - 0x4];
	real minimum_yaw;
	real maximum_yaw;
	byte unknown90[0xb0 - 0x90];
};

/* the vehicle tag's flags at +0x1ec */
struct s_vehicle_tag_flags
{
	dword unknown0 : 11;
	dword supports_ai_driving : 1;
	dword unknown12 : 20;
};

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


struct s_player_view
{
	byte unknown000[0xc0];
	char team;
	byte unknown0c1[0x21c - 0xc1];
};

point3f *object_get_world_position(long object_index, point3f *result);
real vector3f_normalize_get_length(vector3f *v);
real vector2f_signed_angle_between(vector2f const *a, vector2f const *b);

/* an element of g_joint_states as slot type 0x4c sees it */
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

inline void object_seat_unreserve(s_slot_object_view *object, long seat_index)
{
	if (seat_index >= 0 && seat_index < 32)
		object->reserved_seats &= ~(1 << seat_index);
}

/* the outermost vehicle carrying the object */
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

// Finds the driver seat among the vehicle's seats and the object it belongs to, or -1.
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

// Returns the unit in the vehicle's driver seat, or -1.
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

// Tells whether the seat is reserved, kept for a player who got out, or the one the actor just left.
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

/* whether one of the object's seats is free for the actor: false as soon as a listed vehicle is flagged
   at +0x3b4 or a hostile occupant is found */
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

/* false when an enemy of the actor rides the object */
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

/* the player riding the object */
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

PRIVATE __forceinline void object_get_world_forward(long arg_0, vector3f *arg_1)
{
	s_slot_object_view *local_0 = object_get(arg_0);

	if (local_0->parent_index == NONE)
		*arg_1 = local_0->forward;
	else
		matrix_transform_vector(object_node_matrix(object_get(local_0->parent_index), local_0->parent_node), &local_0->forward, arg_1);
}

// Tells whether the prop lies within the turning limits of the fixed gun's gunner seat.
// @retail 0x1b9200
bool vehicle_gun_can_face_prop(long object_index, long prop_index)
{
	s_slot_object_view *object = object_get(object_index);
	s_vehicle_tag_view *tag = (s_vehicle_tag_view *)g_tag_instances[object->tag_index & 0xffff].bytes;
	bool result = false;

	if (prop_index != NONE && tag->movement_class == 6 && object->parent_index == NONE)
	{
		/* Each arm sets the result: with one store ahead of the test the scan's
		   count and index trade registers and the cleared seat takes its own zero. */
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

// Tells whether the actor is alert or a player rides in its vehicle.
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

// Starts roaming the squad's areas by vehicle when there are two or more and a reason to drive.
// @retail 0x1b94c0
short __stdcall actor_behavior_vehicle_patrol_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_vehicle_should_drive(actor_index) && actor_behavior_patrol_priority(actor_index) > 0)
		result = 0x6d;
	return result;
}

// Starts driving to the squad's area when there is one and a reason to drive.
// @retail 0x1b9500
short __stdcall actor_behavior_vehicle_area_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_vehicle_should_drive(actor_index) && actor_behavior_squad_area_priority(actor_index) > 0)
		result = 0x6b;
	return result;
}

/* the vehicle's entry in the actor's character tag says when the actor
   wants to be in it */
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

// Returns the priority for accepting an invitation to get into a vehicle.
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

// Gives back the reserved seat, and all the vehicle's seats when the last member leaves the joint.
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
			long local_0 = (word)count;
			do
			{
				s_object_header_view *header = object_header_get(seat->object_index);

				if (header->type == 1)
					object_seat_unreserve((s_slot_object_view *)header->object, seat->seat_index);
				seat++;
			}
			while (--local_0);
		}
	}
}

// Matches retail. The slot is read ahead of the test on the actor (0x1ba8cd), as in actor_behavior_body_visit_move, actor_behavior_blocker_leap_evaluate and actor_behavior_vehicle_board_start;
// slot_state_get's test for a missing slot leaves no code. The order of the four locals is needed for the match.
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

/* the unit fields actor_vehicle_is_in_reach reads */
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

/* random_real_between's distance_sq3f (0x24550), inlined */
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

/* whether the unit is close enough to the actor (and slow enough) for it */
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

/* a player as slot test 0x4d sees it */
struct s_player_unit_view
{
	byte unknown00[0x2c];
	long unit_index;
};

short actor_behavior_find_level(long owner_index, short type);
struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

/* slot test 0x4d: the actor boards the vehicle of a friendly player near
   enough to it */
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

// Picks the best empty vehicle near the actor in a fight, to enter it or first to turn it upright.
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


// Sends the actor to a friendly player's vehicle when it is near and has a free seat.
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

/* slot test 0x4e: the actor goes for the vehicle it was told to use */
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

/* invites the clump members to the joint, the nearest first, when the
   object has more than one seat to take */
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

// Clears the chosen vehicle when that object goes away.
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

s_slot_handler_0 g_actor_behavior_vehicle_patrol =
{
	0x5f, 0, 0xbff, -2, 0, actor_behavior_vehicle_patrol_trigger
};

s_slot_handler_0 g_actor_behavior_vehicle_area =
{
	0x60, 0, 0xbff, -2, 0, actor_behavior_vehicle_area_trigger
};

long g_actor_behavior_vehicle_crouch_trigger_mask = 0xbfe;

// retail sets mask at start-up from the constant at g_actor_behavior_vehicle_crouch_trigger_mask
s_slot_handler_0 g_actor_behavior_vehicle_crouch =
{
	0x5e, 0, 0, -2, 0, actor_behavior_vehicle_crouch_trigger
};
static c_slot_mask_initializer actor_vehicle_crouch_initialize_mask(g_actor_behavior_vehicle_crouch.mask, g_actor_behavior_vehicle_crouch_trigger_mask);

long g_actor_behavior_vehicle_entry_trigger_mask = 0x7fe;

// retail sets mask at start-up from the constant at g_actor_behavior_vehicle_entry_trigger_mask
s_slot_handler_0 g_actor_behavior_player_vehicle =
{
	0x4d, 0, 0, -2, 0, actor_behavior_player_vehicle_trigger
};
static c_slot_mask_initializer actor_player_vehicle_initialize_mask(g_actor_behavior_player_vehicle.mask, g_actor_behavior_vehicle_entry_trigger_mask);

// retail sets mask at start-up from the constant at g_actor_behavior_vehicle_entry_trigger_mask
s_slot_handler_0 g_actor_behavior_vehicle_reentry =
{
	0x4e, 0, 0, -2, 0, actor_behavior_vehicle_reentry_trigger
};
static c_slot_mask_initializer actor_vehicle_reentry_initialize_mask(g_actor_behavior_vehicle_reentry.mask, g_actor_behavior_vehicle_entry_trigger_mask);

long g_actor_behavior_vehicle_seek_trigger_mask = 0x7fe;

// retail sets mask at start-up from the constant at g_actor_behavior_vehicle_seek_trigger_mask
s_slot_handler_0 g_actor_behavior_vehicle_seek =
{
	0x4f, 0, 0, -2, 0, actor_behavior_vehicle_seek_trigger
};
static c_slot_mask_initializer actor_vehicle_seek_initialize_mask(g_actor_behavior_vehicle_seek.mask, g_actor_behavior_vehicle_seek_trigger_mask);

long g_actor_behavior_vehicle_enter_mask = 0x1ffe;

// retail sets mask at start-up from the constant at g_actor_behavior_vehicle_enter_mask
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

/* slot type 0x4c's evaluate: fails when the element or its target is gone or ten seconds
   have passed; an actor in a vehicle finishes, unless the element has more than one member
   and the actor's +0x266 flag is set */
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

/* the distance between two points on the ground plane */
static inline real distance2d(point2f const *a, point2f const *b)
{
	point2f offset;

	vector2d_from_points2d(b, a, &offset);
	return magnitude2d((vector2f const *)&offset);
}

struct s_seat_approach_result
{
	point3f point;
	vector3f direction;
	real score;
	bool close;
	bool facing;
	bool approaching;
};

/* whether the actor can take the seat, with the seat's entry point, the
   approach direction and a score for choosing between seats */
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

// Checks that the chosen seat can still be taken, or releases it and chooses another.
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

// Accepts an invitation into a vehicle or starts a joint about one, then chooses and reserves a seat.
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

// Updates squads when an actor gets into a vehicle: joins its crew, claims it or turns out enemies.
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
long joint_count_invited_participants(joint_state const *arg_0);
bool __stdcall vehicle_find_approach_point(long arg_0, long arg_1, point3f const *arg_2,
    s_path_node_position *arg_3, long *arg_4, bool arg_5, bool *arg_6);
real actor_get_remaining_path_length(long arg_0);
bool actor_is_following_path(long arg_0);

// Walks the actor to its seat's entry point and asks its unit to get in once it is close and faces it.
// @retail 0x1ba5c0
bool __stdcall actor_behavior_vehicle_enter_move(long arg_0, s_slot *arg_1, long arg_2)
{
    s_actor_view *local_0 = actor_get(arg_0);
    s_seat_selection *local_2 = (s_seat_selection *)((byte *)arg_1 + 0x1c);
    s_4c_element *local_3 = (s_4c_element *)arg_2;
    volatile bool local_4 = true;
    if (local_2->object_index == NONE || local_3->object_index == NONE)
    {
        local_4 = false;
        return local_4;
    }
    if (local_0->vehicle_index != NONE || (local_2->flags & 2))
        return local_4;
    if (*(short *)((byte *)local_3 + 2) <= 0 &&
        (short)joint_count_invited_participants((joint_state *)local_3) != 0)
        return local_4;
    if (*((byte *)local_0 + 0x5d8) || !vehicle_is_free_of_enemies(arg_0, local_3->object_index) ||
        !actor_vehicle_is_in_reach(arg_0, local_3->object_index, !(local_2->flags & 1),
            ((s_slot_4c *)((byte *)local_2 - 0x1c))->near_radius, ((s_slot_4c *)((byte *)local_2 - 0x1c))->far_radius, true))
    {
        local_4 = false;
        return local_4;
    }
    s_seat_approach_result local_5;
    if (!actor_update_seat_selection(arg_0, local_2, false, local_3, &local_5))
    {
        local_4 = false;
        return local_4;
    }
    vehicle_set_seat_reservation(local_2->object_index, local_2->seat_index, true);
    ((s_slot_4c *)((byte *)local_2 - 0x1c))->point = *(point3f *)&local_5.direction;
    if (local_5.approaching)
    {
        ++*(short *)((byte *)((s_slot_4c *)((byte *)local_2 - 0x1c)) + 0x30);
        if ((real)*(short *)((byte *)((s_slot_4c *)((byte *)local_2 - 0x1c)) + 0x30) * g_game_time_globals->rate >= 1.0f)
            goto submit_request;
    }
    else
        *(short *)((byte *)((s_slot_4c *)((byte *)local_2 - 0x1c)) + 0x30) = 0;
    if (local_5.close && local_5.facing)
    {
submit_request:
        s_unit_request local_7;
        local_7.type = 0x1c;
        local_7.vehicle_entry.object_index = local_2->object_index;
        local_7.vehicle_entry.seat_index = local_2->seat_index;
        local_7.vehicle_entry.skips_entry_animation = false;
        local_7.vehicle_entry.forces_seat_entry = false;
        local_4 = unit_request_dispatch(local_0->unit_index, &local_7);
    }
    else if (local_5.close)
        actor_reset_movement_goal(arg_0);
    else if (local_0->can_update_path)
    {
        s_path_node_position local_8;
        long local_9;
        bool local_10;
        bool local_14;
        if (!vehicle_find_approach_point(arg_0, local_2->object_index, &local_5.point,
            &local_8, &local_9, false, &local_10))
            goto reset_attempts;
        local_14 = actor_set_point_goal(arg_0, &local_8, local_9,
            local_10 ? NONE : local_2->object_index, false);
        local_4 = local_14;
        if (local_14)
        {
reset_attempts:
            local_2->path_failure_count = 0;
        }
        else
        {
            ++local_2->path_failure_count;
            short local_11 = (local_2->flags & 1) ? 5 : 50;
            if ((short)local_2->path_failure_count > local_11)
            {
                local_4 = false;
                actor_get(arg_0)->can_update_path = false;
            }
            else
                local_4 = true;
        }
    }
    bool local_12;
    if (actor_is_following_path(arg_0))
    {
        local_12 = 1.0f > actor_get_remaining_path_length(arg_0);
        if (local_12)
            local_2->flags |= 4;
        else
            local_2->flags &= ~4;
        return local_4;
    }
    else
    {
        vector3f local_13;
        vector3d_from_points3d(&local_0->position, &local_5.point, &local_13);
        real square = local_13.k * local_13.k;
        square += local_13.i * local_13.i;
        square += local_13.j * local_13.j;
        local_12 = 1.0f > square;
    }
    if (local_12)
        local_2->flags |= 4;
    else
        local_2->flags &= ~4;
    return local_4;
}
