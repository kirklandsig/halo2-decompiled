// @flags /O2 /Ob1 /arch:SSE /Gr
/* What scripts can ask of units and make them do: health and shields, entering and leaving seats, scripted
   animations, camouflage and single flags. The script evaluators in hs_game_evaluators.cpp call these. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_script_functions.h"
#include "script_object_list.h"
#include "unit_requests.h"
#include "units.h"
#include "object_iterator.h"
#include "object_default_placement.h"
#include "animation_playback_sampling.h"
#include <string.h>

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

/* the unit fields that this file uses; the first part holds for any object */
struct s_scripted_unit
{
	long definition_index;
	byte unknown004[0x14 - 4];
	long parent_index;
	byte unknown018[0x88 - 0x18];
	vector3f linear_velocity;
	byte unknown094[0xaa - 0x94];
	byte object_type;
	byte unknown0ab[0xd4 - 0xab];
	long replication_index;
	byte unknown0d8[0xe4 - 0xd8];
	real maximum_body_vitality;
	real maximum_shield_vitality;
	real body_vitality;
	real shield_vitality;
	byte unknownf4[0x10a - 0xf4];
	union
	{
		word flags10a;
		struct
		{
			word : 2;
			word is_body_depleted : 1;
			word : 13;
		};
	};
	byte unknown10c[0x12a - 0x10c];
	short animation_offset;
	byte unknown12c[0x134 - 0x12c];
	union
	{
		dword unit_flags;
		struct
		{
			dword : 16;
			dword unit_flag16 : 1;
			dword : 2;
			dword unit_flag19 : 1;
			dword : 12;
		};
	};
	byte unknown138[0x1fc - 0x138];
	short parent_seat_index;
	byte unknown1fe[0x212 - 0x1fe];
	char weapon_index_a;
	char weapon_index_b;
	byte unknown214[0x218 - 0x214];
	long weapon_object_indices[4];
	byte unknown228[0x2b8 - 0x228];
	real rate;
	byte unknown2bc[0x33e - 0x2bc];
	short animation_control_offset;
	byte unknown340[0x346 - 0x340];
	short actions_offset;
	struct s_scripted_biped_flags
	{
		word is_airborne : 1;
		word : 15;
	} biped_flags;
};

/* the unit's animation state, at the offset that the unit holds at +0x12a */
struct s_unit_current_animation_view
{
	long channel_graph_index;
	byte unknown04[2];
	short animation_index;
	byte unknown08[0x68 - 8];
	long graph_tag_index;
	byte animation_state_flags;
	byte unknown6d[0x7c - 0x6d];
	long state_name;
};

/* the unit's actions, at the offset that the unit holds at +0x346; the bit is that of request type 0x32 */
struct s_unit_surprise_action_view
{
	byte unknown0[8];
	dword : 18;
	dword is_surprised : 1;
	dword : 13;
};

struct s_scripted_unit_header
{
	byte unknown00[8];
	s_scripted_unit *object;
};

inline s_scripted_unit *scripted_unit_get(long object_index)
{
	return ((s_scripted_unit_header *)g_object_headers->data)[object_index & 0xffff].object;
}

struct s_blend_counter;
void animation_blend_counter_set(s_blend_counter *p, char flag, real x);

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

/* sets the greatest health and shield of an object that is not dead and fills both up */
inline void object_set_maximum_vitality(long object_index, real maximum_body_vitality, real maximum_shield_vitality)
{
	if (object_index != NONE)
	{
		s_scripted_unit *object = scripted_unit_get(object_index);
		if (!TEST_FIELD_BIT(object->is_body_depleted))
		{
			object->maximum_body_vitality = maximum_body_vitality;
			object->maximum_shield_vitality = maximum_shield_vitality;
			object->body_vitality = maximum_body_vitality > 0.0f ? 1.0f : 0.0f;
			object->shield_vitality = maximum_shield_vitality > 0.0f ? 1.0f : 0.0f;
		}
	}
}

/* Sets the greatest health and shield of every object in a list. Both are then full, or empty where the
   maximum is zero. Dead objects are left as they are. */
// @retail 0x11a220
void object_list_set_health_limits(long list_index, real maximum_body_vitality, real maximum_shield_vitality)
{
	long reference_index;
	long object_index = script_list_head_object(list_index, &reference_index);
	while (object_index != NONE)
	{
		object_set_maximum_vitality(object_index, maximum_body_vitality, maximum_shield_vitality);
		object_index = script_list_advance_reference(&reference_index);
	}
}

struct s_damage_owner;
extern s_damage_owner const *g_damage_owner_none;
void object_mark_shield_depleted(long object_index);
void __stdcall object_mark_body_depleted(long object_index, s_damage_owner const *owner, bool notify_parent, bool unknown);

/* Sets the health and shield of an object that is not dead. The values are in the units of the object's
   maximums, which they cannot exceed; the object stores fractions of these. What falls to zero counts as
   depleted, so an object whose health becomes zero dies. */
// @retail 0x11a320
void object_set_health_and_shield(long object_index, real body_vitality, real shield_vitality)
{
	if (object_index != NONE)
	{
		s_scripted_unit *object = scripted_unit_get(object_index);
		if (!TEST_FIELD_BIT(object->is_body_depleted))
		{
			real shield;

			if (object->maximum_shield_vitality <= 0.0f)
				shield = 0.0f;
			else if (shield_vitality >= object->maximum_shield_vitality)
				shield = 1.0f;
			else
				shield = shield_vitality / object->maximum_shield_vitality;

			if (object->maximum_body_vitality <= 0.0f)
				body_vitality = 0.0f;
			else if (body_vitality >= object->maximum_body_vitality)
				body_vitality = 1.0f;
			else
				body_vitality = body_vitality / object->maximum_body_vitality;

			if (object->shield_vitality > 0.0f && shield <= 0.0f)
				object_mark_shield_depleted(object_index);
			object->shield_vitality = shield;

			if (object->body_vitality > 0.0f && body_vitality <= 0.0f)
				object_mark_body_depleted(object_index, g_damage_owner_none, true, false);
			object->body_vitality = body_vitality;
		}
	}
}

/* calls object_set_health_and_shield for every object in a list */
// @retail 0x11a430
void object_list_set_health_and_shield(long list_index, real body_vitality, real shield_vitality)
{
	long reference_index;
	long object_index = object_list_get_first_inlined(list_index, &reference_index);
	while (object_index != NONE)
	{
		object_set_health_and_shield(object_index, body_vitality, shield_vitality);
		object_index = script_list_advance_reference(&reference_index);
	}
}

/* whether the unit holds a weapon of the given definition in one of its hands */
// @retail 0x11a4d0
bool unit_is_holding_weapon_type(long unit_index, long definition_index)
{
	bool result = false;

	if (unit_index != NONE && definition_index != NONE)
	{
		s_record_pool *globals = g_object_headers;
		s_scripted_unit *unit = scripted_unit_get(unit_index);
		short weapon_index = unit->weapon_index_a;
		if (weapon_index != NONE)
		{
			long weapon_object_index = unit->weapon_object_indices[weapon_index];
			if (weapon_object_index != NONE && ((s_scripted_unit_header *)globals->data)[weapon_object_index & 0xffff].object->definition_index == definition_index)
				result = true;
		}
		weapon_index = unit->weapon_index_b;
		if (weapon_index != NONE)
		{
			long weapon_object_index = unit->weapon_object_indices[weapon_index];
			if (weapon_object_index != NONE && ((s_scripted_unit_header *)globals->data)[weapon_object_index & 0xffff].object->definition_index == definition_index)
				result = true;
		}
	}
	return result;
}

/* Sets or clears, for every unit in a list, the flag that keeps damage from pushing the unit and from
   making it play a reaction. */
// @retail 0x11a570
void unit_list_set_hit_reactions_disabled(long list_index, bool flag)
{
	long reference_index;
	long object_index = script_list_head_object(list_index, &reference_index);
	while (object_index != NONE)
	{
		s_scripted_unit *unit = (s_scripted_unit *)object_try_get(object_index, 3);
		if (unit)
		{
			if (flag)
				unit->unit_flag19 = true;
			else
				unit->unit_flag19 = false;
		}
		object_index = script_list_advance_reference(&reference_index);
	}
}

/* Marks every unit in a list so that the weapons and grenades it gives up are deleted instead of dropped
   (unit_discard_object). There is no way here to take the mark back. */
// @retail 0x11a680
void unit_list_set_delete_dropped_items(long list_index)
{
	long reference_index;
	long object_index = script_list_head_object(list_index, &reference_index);
	while (object_index != NONE)
	{
		s_scripted_unit *unit = (s_scripted_unit *)object_try_get(object_index, 3);
		if (unit)
			unit->unit_flag16 = true;
		object_index = script_list_advance_reference(&reference_index);
	}
}

// Sets or clears bit 20 of the unit's flags. In both cases the unit stops: its velocity becomes zero, and a
// biped (object type 0) no longer counts as airborne.
// @retail 0x11a770
void unit_set_motion_stopped(long unit_index, bool flag)
{
	if (unit_index != NONE)
	{
		s_scripted_unit *unit = scripted_unit_get(unit_index);
		SET_FLAG(unit->unit_flags, 20, flag);
		unit->linear_velocity = *g_real_math_zero_vector3d;
		if (unit->object_type == 0)
		{
			s_scripted_unit::s_scripted_biped_flags *flags = &scripted_unit_get(unit_index)->biped_flags;
			flags->is_airborne = false;
		}
	}
}

// Switches on or off the function value 0x90005a1 of a unit, which is 1 while the unit is alive
// (unit_get_function_value). The unit's flag means that it is off.
// @retail 0x11a7f0
void unit_set_alive_value_exported(long unit_index, bool flag)
{
	if (unit_index != NONE)
	{
		dword *flags = &scripted_unit_get(unit_index)->unit_flags;
		SET_FLAG(*flags, 18, !flag);
	}
}

void simulation_entity_mark_changed(long index, dword mask);
void unit_end_active_camouflage(long unit_index, real rate);

/* Fades the unit's active camouflage in or out over the given seconds, or one tick if that is longer. The
   unit stores a rate per second: the two factors of 0.25 cancel out. */
// @retail 0x11a830
void unit_set_camouflage_over_time(long unit_index, bool flag, real seconds)
{
	if (unit_index != NONE)
	{
		real minimum = g_game_time_globals->rate;
		if (!(seconds > minimum))
			seconds = minimum;
		real rate = 1.0f / (seconds * 0.25f);
		if (flag)
		{
			s_scripted_unit *unit = scripted_unit_get(unit_index);
			unit->unit_flags |= FLAG(3);
			unit->rate = rate * 0.25f;
			long index = scripted_unit_get(unit_index)->replication_index;
			if (index != NONE)
				simulation_entity_mark_changed(index, 0x800000);
		}
		else
		{
			unit_end_active_camouflage(unit_index, rate);
		}
	}
}

// Asks the unit to play the animation that brings it out of its parked pose.
// @retail 0x11a8c0
void unit_play_unparking_animation(long unit_index)
{
	s_unit_request request;
	memset(&request, 0, sizeof(request));
	request.type = 0x17;
	request.playback_options.animation_variant = false;
	request.playback_options.should_hold_animation = false;
	unit_request_dispatch(unit_index, &request);
}

// Asks the unit to play the animation that takes it into its parked pose.
// @retail 0x11a910
void unit_play_parking_animation(long unit_index)
{
	s_unit_request request;
	memset(&request, 0, sizeof(request));
	request.type = 0x18;
	unit_request_dispatch(unit_index, &request);
}

// Tells whether a living unit is performing request type 0x32, the animation during which it spawns a squad
// (unit_action_begin_squad_spawn).
// @retail 0x11a960
bool unit_is_surprised(long unit_index)
{
	bool result = false;
	if (unit_index != NONE)
	{
		s_scripted_unit *unit = scripted_unit_get(unit_index);
		if (!TEST_FIELD_BIT(unit->is_body_depleted))
			result = ((s_unit_surprise_action_view *)((byte *)unit + unit->actions_offset))->is_surprised;
	}
	return result;
}

// Fades the unit's aiming from its second pose to its first, in which an actor may fire. There are 30 ticks
// to a second here.
// @retail 0x11aac0
void unit_aim_blend_to_first_screen(long unit_index, short ticks)
{
	if (unit_index != NONE)
	{
		s_scripted_unit *unit = scripted_unit_get(unit_index);
		animation_blend_counter_set((s_blend_counter *)((byte *)unit + unit->animation_control_offset + 0x88), false, (real)ticks * (1.0f / 30.0f));
	}
}

// Fades the unit's aiming from its first pose to its second, in which an actor does not fire. There are 30
// ticks to a second here.
// @retail 0x11ab10
void unit_aim_blend_to_second_screen(long unit_index, short ticks)
{
	if (unit_index != NONE)
	{
		s_scripted_unit *unit = scripted_unit_get(unit_index);
		animation_blend_counter_set((s_blend_counter *)((byte *)unit + unit->animation_control_offset + 0x88), true, (real)ticks * (1.0f / 30.0f));
	}
}

/* the seats of a unit's tag */
struct s_unit_seats_definition_view
{
	byte unknown000[0x1c8];
	long seat_count;
	s_unit_seat_definition *seats;
};

inline s_unit_seats_definition_view *scripted_unit_get_definition(s_scripted_unit *unit)
{
	return (s_unit_seats_definition_view *)g_tag_instances[unit->definition_index & 0xffff].bytes;
}

/* a walk over all units: the current unit, then the walk over the objects */
struct s_scripted_unit_iterator
{
	s_scripted_unit *unit;
	s_object_table_cursor iterator;
};

inline void unit_iterator_new(s_scripted_unit_iterator *iterator)
{
	object_iterator_new(&iterator->iterator, 3, 0);
}

inline bool unit_iterator_next(s_scripted_unit_iterator *iterator)
{
	iterator->unit = (s_scripted_unit *)object_advance_walk(&iterator->iterator);
	return iterator->unit != NULL;
}

/* lists the seats of an object and of the units riding it; returns their number */
inline long object_get_seats(long object_index, s_object_seat *seats, short maximum_count)
{
	short count = 0;
	unit_collect_seats(object_index, seats, &count, maximum_count);
	return count;
}

long unit_collect_filtered_seats(long unit_index, long filter_range, long seat_type, long occupancy, s_object_seat *results, long maximum_count);

/* Whether the unit sits in a seat of the vehicle or of a unit riding it. The seat must have the label,
   unless that is NONE. */
// @retail 0x11ab60
bool unit_is_in_vehicle_seat(long vehicle_index, long label, long unit_index)
{
	bool result = false;
	if (vehicle_index != NONE && unit_index != NONE)
	{
		s_scripted_unit *unit = scripted_unit_get(unit_index);
		if (object_try_get(vehicle_index, 3))
		{
			short seat_count = 0;
			s_object_seat seats[64];
			unit_collect_seats(vehicle_index, seats, &seat_count, 64);
			for (long i = 0; i < seat_count; i++)
			{
				if ((label == NONE || label == seats[i].definition->label) &&
					unit->parent_index == seats[i].object_index && unit->parent_seat_index == seats[i].seat_index)
				{
					result = true;
					goto done;
				}
			}
		}
	}
done:
	return result;
}

/* Whether any unit in the list sits in a seat of the vehicle or of a unit riding it. The seat must have
   the label, unless that is NONE. */
// @retail 0x11ac30
bool vehicle_seat_has_unit_from_list(long vehicle_index, long label, long list_index)
{
	bool result = false;
	if (vehicle_index != NONE)
	{
		s_object_seat seats[64];
		long count = object_get_seats(vehicle_index, seats, 64);
		for (long i = 0; i < count; i++)
		{
			long seat_index = seats[i].seat_index;
			long object_index = seats[i].object_index;
			if (label == NONE || label == seats[i].definition->label)
			{
				s_scripted_unit_iterator iterator;
				unit_iterator_new(&iterator);
				while (unit_iterator_next(&iterator))
				{
					if (iterator.unit->parent_index == object_index && iterator.unit->parent_seat_index == seat_index)
					{
						long reference_index;
						long list_object_index = script_list_head_object(list_index, &reference_index);
						while (list_object_index != NONE && iterator.iterator.object_index != list_object_index)
							list_object_index = script_list_advance_reference(&reference_index);
						if (iterator.iterator.object_index == list_object_index)
							result = true;
						break;
					}
				}
			}
		}
	}
	return result;
}

/* Makes a living unit enter the first seat of the vehicle that has the label, is free and suits the unit. A
   unit that sits in another seat leaves it at once first (request 0x1e), even if it then finds no new one. */
// @retail 0x11ade0
void unit_enter_seat_with_label(long unit_index, long vehicle_index, long label)
{
	if (unit_index != NONE && vehicle_index != NONE && label)
	{
		s_scripted_unit *unit = scripted_unit_get(unit_index);
		if (!TEST_FIELD_BIT(unit->is_body_depleted))
		{
			if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
				unit_request_by_type(unit_index, 0x1e);
			if (unit->parent_index == NONE)
			{
				s_unit_seats_definition_view *definition = scripted_unit_get_definition(scripted_unit_get(vehicle_index));
				for (long seat_index = 0; seat_index < definition->seat_count; seat_index++)
				{
					if (label == definition->seats[seat_index].label &&
						unit_seat_find_seated_child(vehicle_index, seat_index) == NONE &&
						unit_is_seat_compatible(unit_index, vehicle_index, seat_index))
					{
						s_unit_request request;
						request.type = 0x1c;
						request.vehicle_entry.object_index = vehicle_index;
						request.vehicle_entry.seat_index = seat_index;
						request.vehicle_entry.skips_entry_animation = false;
						request.vehicle_entry.forces_seat_entry = false;
						unit_request_dispatch(unit_index, &request);
						break;
					}
				}
			}
		}
	}
}

/* Makes a unit in a vehicle board the seat that its own seat leads to (request 0x1f). The label does not
   choose the seat: the request is sent if any seat of the vehicle has it. */
// @retail 0x11af10
void unit_board_seat_of_current_vehicle(long unit_index, long label)
{
	if (label)
	{
		s_scripted_unit *unit = scripted_unit_get(unit_index);
		if (unit->parent_index != NONE)
		{
			s_scripted_unit *parent = scripted_unit_get(unit->parent_index);
			if (parent->object_type == 1)
			{
				s_unit_seats_definition_view *definition = scripted_unit_get_definition(parent);
				for (long seat_index = 0; seat_index < definition->seat_count; seat_index++)
				{
					if (label == definition->seats[seat_index].label)
					{
						unit_request_by_type(unit_index, 0x1f);
						break;
					}
				}
			}
		}
	}
}

/* Makes the unit leave its seat: mode 0 gets out, 1 is thrown out, 2 is thrown out and dies, 3 gets out in
   a hurry. For modes 1 and 2 the original does not set the byte after the flag, which
   unit_action_vehicle_ejection reads as an order to end an ejection at once. */
// @retail 0x11af90
void unit_leave_seat_by_mode(long unit_index, short mode)
{
	if (unit_index != NONE)
	{
		s_scripted_unit *unit = scripted_unit_get(unit_index);
		if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
		{
			s_unit_request request;
			if (mode == 0)
			{
				unit_request_by_type(unit_index, 0x1d);
			}
			else if (mode == 1)
			{
				request.type = 0x20;
				request.vehicle_ejection.animation_variant = false;
				unit_request_dispatch(unit_index, &request);
			}
			else if (mode == 2)
			{
				request.type = 0x20;
				request.vehicle_ejection.animation_variant = true;
				unit_request_dispatch(unit_index, &request);
			}
			else if (mode == 3)
			{
				request.type = 0x1d;
				request.dismount.animation_variant = true;
				unit_request_dispatch(unit_index, &request);
			}
		}
	}
}

/* Puts the units in a list into the free seats of the vehicle that the seat filter allows, each into the
   first that suits it, and returns how many got in. A unit that rides something leaves it at once first. The
   pragmas are written to match the original's code, which calls script_list_head_object here. */
// @retail 0x11b0c0
short vehicle_load_units_from_list(long vehicle_index, long filter_range, long list_index)
{
	long result = 0;
	if (vehicle_index != NONE && !TEST_FIELD_BIT(scripted_unit_get(vehicle_index)->is_body_depleted))
	{
		s_object_seat seats[64];
		long seat_count = unit_collect_filtered_seats(vehicle_index, filter_range, 4, 2, seats, 64);
		if (seat_count > 0)
		{
			long reference_index;
#pragma inline_depth(0)
			long object_index = script_list_head_object(list_index, &reference_index);
#pragma inline_depth()
			while (object_index != NONE)
			{
				s_scripted_unit *unit = scripted_unit_get(object_index);
				if ((1 << unit->object_type) & 3)
				{
					for (long i = 0; i < seat_count; i++)
					{
						s_object_seat *seat = &seats[i];
						if (seat->object_index != NONE && unit_is_seat_compatible(object_index, seat->object_index, seat->seat_index))
						{
							s_unit_request request;
							if (unit->parent_index != NONE)
								unit_request_by_type(object_index, 0x1e);
							request.type = 0x1c;
							request.vehicle_entry.object_index = seat->object_index;
							request.vehicle_entry.seat_index = seat->seat_index;
							request.vehicle_entry.skips_entry_animation = false;
							request.vehicle_entry.forces_seat_entry = false;
							if (unit_request_dispatch(object_index, &request))
							{
								seat->object_index = NONE;
								result++;
								break;
							}
						}
					}
				}
				object_index = script_list_advance_reference(&reference_index);
			}
		}
	}
	return (short)result;
}

/* makes the units leave the seats of the vehicle that the seat filter allows; returns how many started to */
// @retail 0x11b2b0
short vehicle_unload_riders(long vehicle_index, long filter_range)
{
	short result = 0;
	if (vehicle_index != NONE)
	{
		s_object_seat seats[64];
		long seat_count = unit_collect_filtered_seats(vehicle_index, filter_range, 4, 1, seats, 64);
		for (long i = 0; i < seat_count; i++)
		{
			s_object_seat *seat = &seats[i];
			if (seat->object_index != NONE)
			{
				long occupant = unit_seat_find_seated_child(seat->object_index, seat->seat_index);
				if (occupant != NONE)
				{
					s_unit_request request;
					memset(&request, 0, sizeof(request));
					request.type = 0x1d;
					if (unit_request_dispatch(occupant, &request))
						result++;
				}
			}
		}
	}
	return result;
}

long players_first_active_local_player(void);
bool local_player_is_active(long local_player_index);
long player_get_index(long local_player_index);

/* the player fields that this file uses */
struct s_scripted_player
{
	byte unknown000[0x2c];
	long unit_index;
	byte unknown030[0x21c - 0x30];
};

/* makes the unit of the first active local player strike (request 0x1a) */
// @retail 0x11b350
void local_player_force_melee(void)
{
	long local_player_index = players_first_active_local_player();
	if (local_player_is_active(local_player_index))
	{
		long player_index = player_get_index(local_player_index);
		long unit_index = ((s_scripted_player *)g_player_records->data)[player_index & 0xffff].unit_index;
		if (unit_index != NONE)
		{
			s_unit_request request;
			memset(&request, 0, sizeof(request));
			request.type = 0x1a;
			request.melee_animation.animation_variant = 0;
			unit_request_dispatch(unit_index, &request);
		}
	}
}

// Sets or clears the flag that keeps a standing biped from playing its turning animations.
// @retail 0x11b3e0
void biped_set_stationary_turn_disabled(long unit_index, bool flag)
{
	if (unit_index != NONE)
	{
		dword *flags = &scripted_unit_get(unit_index)->unit_flags;
		SET_FLAG(*flags, 11, flag);
	}
}

// Allows or forbids that players enter the seats of this unit.
// @retail 0x11b420
void vehicle_set_player_entry_allowed(long unit_index, bool flag)
{
	if (unit_index != NONE)
	{
		dword *flags = &scripted_unit_get(unit_index)->unit_flags;
		SET_FLAG(*flags, 12, !flag);
	}
}

// Sets or clears the flag by which, in the campaign, the unit takes no damage from units of any team but the
// players' (team 1). Damage without an owner still counts.
// @retail 0x11b460
void unit_set_only_hurt_by_player_team(long unit_index, bool flag)
{
	if (unit_index != NONE)
	{
		dword *flags = &scripted_unit_get(unit_index)->unit_flags;
		SET_FLAG(*flags, 31, flag);
	}
}

/* the part of the object globals that this file reads */
struct s_object_globals_animation_flag_view
{
	byte unknown00[0x80];
	bool should_hold_animation_end;
};

/* The unit's animation control, at the offset that the unit holds at +0x33e.
   unit_animation_play_from_graph sets the bit named attached when the animation does not hold its end; it
   says nothing about the attached object. */
struct s_unit_scripted_animation
{
	union
	{
		byte flags;
		struct
		{
			word : 4;
			word active : 1;
			word : 3;
			word attached : 1;
			word : 7;
		};
	};
	byte unknown02[0x28 - 2];
	long attached_object_index;
};

/* the object flags at +4 */
struct s_unit_object_flags_view
{
	byte unknown000[4];
	dword : 1;
	dword is_always_active : 1;
	dword : 30;
};

bool unit_animation_play_from_graph(long animation_graph_index, long unit_index, long animation_name, bool flag, bool global_flag);
void object_blend_node_orientations(long object_index, real seconds);
void object_cancel_pose_blend(long unit_index);

/* Plays an animation of any graph on a unit, in a loop if flag is set, and keeps the unit active
   meanwhile. interpolate blends from the present pose over 0.267 seconds. With an attached object the unit
   leaves its parent and the physics world and moves to the origin, as unit_adjust_root_matrix then places it
   relative to that object. */
// @retail 0x11b520
bool unit_start_scripted_animation(long unit_index, long animation_graph_index, long animation_name, bool interpolate,
	long attached_object_index, bool flag)
{
	bool result = false;

	if (unit_index != NONE && animation_graph_index != NONE)
	{
		s_scripted_unit *unit = scripted_unit_get(unit_index);
		bool global_flag = ((s_object_globals_animation_flag_view *)g_object_globals)->should_hold_animation_end;
		if (unit_animation_play_from_graph(animation_graph_index, unit_index, animation_name, flag, global_flag))
		{
			struct s_flags_view
			{
				byte unknown000[4];
				dword flags;
			} *flags = (s_flags_view *)scripted_unit_get(unit_index);
			s_unit_scripted_animation *animation =
				(s_unit_scripted_animation *)((byte *)unit + unit->animation_control_offset);
			/* Written this way to match the original's code. */
			if (!(bool)((*(dword volatile *)&flags->flags >> 1) & 1))
			{
				flags->flags |= 2;
				object_wake_with_parents(unit_index);
				object_make_active(unit_index);
			}
			if (interpolate)
				object_blend_node_orientations(unit_index, 0.267f);
			else
				object_cancel_pose_blend(unit_index);
			*(word *)&animation->flags |= 0x11;
			animation->attached_object_index = attached_object_index;
			if (attached_object_index != NONE)
			{
				object_detach_by_type(unit_index);
				/* The object flags at +0xc0. Written this way to match the original's code. */
				struct s_c0_view
				{
					byte unknown000[0xc0];
					word pad0 : 6;
					word is_in_physics_world : 1;
					word pad1 : 9;
				};
				if (TEST_FIELD_BIT(((s_c0_view *)unit)->is_in_physics_world))
					object_physics_remove_from_world(unit_index);
				object_set_position_and_axes(unit_index, g_real_math_origin3d, g_real_math_forward3d, g_real_math_up3d, NULL, false);
				object_change_velocities_and_wake(unit_index, g_real_math_zero_vector3d, g_real_math_zero_vector3d);
				object_wake_with_parents(unit_index);

				s_object_default_placement_view *placed = object_default_placement_get(unit_index);
				placed->hidden = false;
				if (!TEST_FIELD_BIT(placed->is_in_clusters) && g_object_globals && *(byte *)g_object_globals)
					object_add_to_clusters(unit_index, 0);
				object_make_active(unit_index);
			}
			object_set_physics_at_rest(unit_index, true);
			object_refresh_nodes_and_bounds(unit_index);
			result = true;
		}
	}

	return result;
}

/* Plays a scripted animation on every unit in a list. When one fails, the units after it are left out and the
   result is false. */
// @retail 0x11a9a0
bool unit_list_play_scripted_animation(long list_index, long animation_graph_index, long animation_name, bool interpolate)
{
	bool result = true;
	long reference_index;
	long object_index = object_list_get_first_inlined(list_index, &reference_index);

	while (object_index != NONE)
	{
		if (object_try_get(object_index, 3))
			result = result && unit_start_scripted_animation(object_index, animation_graph_index, animation_name, interpolate, NONE, false);
		object_index = script_list_advance_reference(&reference_index);
	}

	return result;
}

/* plays a scripted animation on a unit from the given frame on, at 30 frames a second */
// @retail 0x11b4a0
bool unit_start_scripted_animation_at_frame(long unit_index, long animation_graph_index, long animation_name, bool interpolate, short frame)
{
	bool result = false;

	if (unit_start_scripted_animation(unit_index, animation_graph_index, animation_name, interpolate, NONE, false))
	{
		real seconds = (real)frame * (1.0f / 30.0f);
		s_scripted_unit *unit = scripted_unit_get(unit_index);
		s_unit_current_animation_view *animation = (s_unit_current_animation_view *)((byte *)unit + unit->animation_offset);
		bool valid = animation->graph_tag_index != NONE && animation->channel_graph_index != NONE && animation->animation_index != NONE;
		if (valid)
			((c_animation_channel *)animation)->set_frame_position(seconds * 30.0f);
		result = true;
	}

	return result;
}

/* the object flags at +0xc0, seen as bytes */
struct s_unit_placement_flags_byte_view
{
	byte unknown000[0xc0];
	byte : 7;
	byte flag_c0_7 : 1;
};

void unit_animation_restore_model_graph(long unit_index);
bool __stdcall unit_animation_base_change(long unit_index, long field_7c, long state_name, long weapon_name, long action_name,
	real blend, bool flags, long mode);
bool unit_animation_set_weapon(long unit_index, long action_name, long state_name, bool flag);
void __stdcall object_physics_add_to_world(long unit_index);
void *render_model_get_model_definition(long render_model_index);
transform4x3f *object_node_transform(long object_index, short node_index);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
bool unit_is_dual_wielding(long unit_index);

/* the object flags at +0xc0, seen as a word */
struct s_unit_placement_flags_view
{
	byte unknown000[0xc0];
	word : 7;
	word blocks_physics_reentry : 1;
};

/* Ends a unit's scripted animation and puts it back into the rest pose (0x400000c) for the weapons it
   holds. field_7c is the animation mode to go back to; 0x7000101, which stands for the present one, becomes
   0x6000085. 0x400054b is the weapon class of a unit with two weapons. If the animation was relative to an
   object and did not hold its end, the unit is placed where its root node is and enters the physics world
   again. */
// @retail 0x11b710
void unit_end_scripted_animation(long unit_index, long field_7c)
{
	if (unit_index != NONE)
	{
		s_scripted_unit *unit = scripted_unit_get(unit_index);
		s_unit_placement_flags_view *object = (s_unit_placement_flags_view *)scripted_unit_get(unit_index);
		s_unit_scripted_animation *animation =
			(s_unit_scripted_animation *)((byte *)unit + unit->animation_control_offset);
		if (TEST_FIELD_BIT(animation->active))
		{
			long attached_object_index = animation->attached_object_index;
			bool attached = TEST_FIELD_BIT(animation->attached);
			animation->active = false;
			animation->attached = false;
			animation->attached_object_index = NONE;

			s_unit_object_flags_view *flags = (s_unit_object_flags_view *)scripted_unit_get(unit_index);
			if (TEST_FIELD_BIT(flags->is_always_active))
				((s_unit_object_flags_view *)scripted_unit_get(unit_index))->is_always_active = false;
			unit_animation_restore_model_graph(unit_index);
			if (field_7c == 0x7000101)
				field_7c = 0x6000085;

			bool dual_wielding = unit_is_dual_wielding(unit_index);
			long state_name = 0x7000101;
			long weapon_name = 0x7000101;
			if (unit->weapon_index_a != NONE)
			{
				long weapon_index = unit->weapon_object_indices[unit->weapon_index_a];
				if (weapon_index != NONE)
				{
					byte *definition = g_tag_instances[scripted_unit_get(weapon_index)->definition_index & 0xffff].bytes;
					state_name = dual_wielding ? 0x400054b : *(long *)(definition + 0x288);
					weapon_name = *(long *)(definition + 0x28c);
				}
			}
			s_unit_current_animation_view *animation_state = (s_unit_current_animation_view *)((byte *)unit + unit->animation_offset);
			animation_state->animation_state_flags &= ~1;
			unit_animation_base_change(unit_index, field_7c, state_name, weapon_name, 0x400000c, 0.0f, true, 2);

			if (unit->weapon_index_b != NONE)
			{
				long weapon_index = unit->weapon_object_indices[unit->weapon_index_b];
				if (weapon_index != NONE)
				{
					byte *definition = g_tag_instances[scripted_unit_get(weapon_index)->definition_index & 0xffff].bytes;
					long secondary_state_name = dual_wielding ? 0x400054b : *(long *)(definition + 0x288);
					unit_animation_set_weapon(unit_index, *(long *)(definition + 0x28c), secondary_state_name, false);
				}
			}

			if (attached && attached_object_index != NONE)
			{
				transform4x3f matrix;
				object_cancel_pose_blend(unit_index);
				byte *model = (byte *)render_model_get_model_definition(
					*(long *)(g_tag_instances[unit->definition_index & 0xffff].bytes + 0x38));
				matrix4x3_concatenate(object_node_transform(unit_index, 0), (transform4x3f *)(*(byte **)(model + 0x4c) + 0x28), &matrix);
				object->blocks_physics_reentry = false;
				if (unit->parent_index == NONE)
				{
					object_set_position_and_axes(unit_index, &matrix.position, &matrix.forward, &matrix.up, NULL, false);
					object_change_velocities_and_wake(unit_index, g_real_math_zero_vector3d, g_real_math_zero_vector3d);
					object_physics_add_to_world(unit_index);
				}
			}
		}
	}
}

real unit_animation_get_elapsed_time(long object_index, real *duration);

/* the seconds left of the unit's scripted animation, whose state name is 0xe0000c2; 0 when none plays */
// @retail 0x11b6b0
real unit_scripted_animation_get_time_left(long unit_index)
{
	real result = 0.0f;
	if (unit_index != NONE)
	{
		s_scripted_unit *unit = scripted_unit_get(unit_index);
		s_unit_current_animation_view *animation = (s_unit_current_animation_view *)((byte *)unit + unit->animation_offset);
		if (animation->graph_tag_index != NONE && animation->channel_graph_index != NONE && animation->animation_index != NONE && animation->state_name == 0xe0000c2)
		{
			real duration;
			real elapsed = unit_animation_get_elapsed_time(unit_index, &duration);
			result = duration - elapsed;
		}
	}
	return result;
}

/* whether the unit plays a scripted animation, whose state name is 0xe0000c2 */
// @retail 0x11b930
bool unit_is_playing_scripted_animation(long unit_index)
{
	bool result = false;
	if (unit_index != NONE)
	{
		s_scripted_unit *unit = scripted_unit_get(unit_index);
		s_unit_current_animation_view *animation = (s_unit_current_animation_view *)((byte *)unit + unit->animation_offset);
		long state_name = NONE;
		if (animation->graph_tag_index != NONE && animation->channel_graph_index != NONE && animation->animation_index != NONE)
			state_name = animation->state_name;
		result = state_name == 0xe0000c2;
	}
	return result;
}
