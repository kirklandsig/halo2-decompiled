// @flags /O2 /Gr
/* Finds seats in vehicles: by kind when a squad is placed, and through the seat filters of the scenario for
   scripts. The last two functions pass a creature's events on to its swarm. */

#include "base_definitions.h"
#include "unit_record.h"
#include "creature_datum.h"
#include "scenario_object_placement.h"
#include "unit_object_type.h"
#include "globals.h"
#include "slot_handler.h"
#include "units.h"
#include "unit_seat_filters.h"
#include "swarm.h"
#include "swarm_update.h"

// Squad placement modes select a seat type in the unit tag. The two orders differ.
enum
{
	k_actor_seat = 0,
	k_mode_for_seat_type_1 = 1,
	k_mode_for_seat_type_2 = 2,
	k_mode_for_seat_type_5 = 3,
	k_vehicle_seat_type_3 = 4,
	k_vehicle_seat_type_4 = 5,
	k_spawn_vehicle_only = 6,
	k_spawn_actor_only = 7
};

enum e_squad_seat_type
{
	_squad_seat_none = 0,
	_squad_seat_type_1 = 1,
	_squad_seat_type_2 = 2,
	_squad_seat_vehicle_3 = 3,
	_squad_seat_vehicle_4 = 4,
	_squad_seat_type_5 = 5
};

enum
{
	_creature_controller_swarm = 0,
	k_seat_filter_first_mask = 0xffff,
	k_seat_filter_count_shift = 16,
	k_seat_filter_word_shift = 5,
	k_seat_filter_bit_mask = 0x1f,
	k_initial_occupancy_limit = 0x7fff
};

// The first matching object definition supplies the allowed seat bits.
struct s_seat_filter
{
	long definition_index;
	dword seats[1];
};
CHECK_SIZE(s_seat_filter, 0x8);

struct s_scenario_seat_filters_view
{
	byte unknown000[0x22c];
	s_seat_filter *seat_filters;
};
CHECK_OFFSET(s_scenario_seat_filters_view, seat_filters, 0x22c);

// Finds the first free seat for the squad placement mode on the unit or its variant children.
// Returns the seat index or NONE and supplies the seat owner on success if requested.
// Adds all occupied seats in the collected list to occupied_count if supplied, regardless of seat type.
// @retail 0x200ee0
short squad_find_available_seat(long object_index, short mode, long *selected_object, short *occupied_count)
{
	// These addresses are taken to match the original's code.
	(void)&mode;
	(void)&selected_object;
	(void)&occupied_count;
	s_object_seat seats[k_unit_seat_search_limit];
	short selected_seat = NONE;
	short count = 0;
	// The vehicle's seats come before those of its variant children.
	unit_collect_seats(object_index, seats, &count, k_unit_seat_search_limit);
	for (short i = 0; i < count; i++)
	{
		s_object_seat *seat = &seats[i];
		long unit_index = seat->object_index;
		word seat_index = seat->seat_index;
		if (unit_seat_find_seated_child(unit_index, (short)seat_index) != NONE)
		{
			if (occupied_count)
				(*occupied_count)++;
		}
		else if (selected_seat == NONE)
		{
			s_unit_seat_definition *seat_definition = seat->definition;
			if (seat_definition->squad_seat_type == _squad_seat_none)
				continue;
			// The default actor search skips seats that carry vehicles.
			switch (mode)
			{
			case k_actor_seat:
				if (seat_definition->squad_seat_type == _squad_seat_vehicle_3)
					continue;
				if (seat_definition->squad_seat_type == _squad_seat_vehicle_4)
					continue;
				break;
			case k_mode_for_seat_type_1:
				if (seat_definition->squad_seat_type != _squad_seat_type_1)
					continue;
				break;
			case k_mode_for_seat_type_2:
				if (seat_definition->squad_seat_type != _squad_seat_type_2)
					continue;
				break;
			case k_mode_for_seat_type_5:
				if (seat_definition->squad_seat_type != _squad_seat_type_5)
					continue;
				break;
			case k_vehicle_seat_type_3:
				if (seat_definition->squad_seat_type != _squad_seat_vehicle_3)
					continue;
				break;
			case k_vehicle_seat_type_4:
				if (seat_definition->squad_seat_type != _squad_seat_vehicle_4)
					continue;
				break;
			case k_spawn_vehicle_only:
			case k_spawn_actor_only:
				// These modes cannot match. The test above already skipped every typeless seat.
				if (seat_definition->squad_seat_type != _squad_seat_none)
					continue;
				break;
			default:
				continue;
			}

			// A variant child can own the seat instead of the root.
			selected_seat = seat_index;
			if (selected_object)
				*selected_object = unit_index;
			if (!occupied_count)
				break;
		}
	}
	return selected_seat;
}

// Searches the squad's vehicle chain for the requested definition and a free seat for mode.
// Return the seat owner on the least occupied vehicle. The first vehicle wins ties.
// Seat type 5 and vehicle-only placement skip reuse so the caller can create a new vehicle.
// @retail 0x201010
long squad_choose_vehicle_for_seat(long object_index, short palette_index, short mode, short *seat_index)
{
	// These addresses are taken to match the original's code.
	(void)&palette_index;
	(void)&mode;
	(void)&seat_index;
	long result = NONE;
	long best_seat_owner = NONE;
	short const *palette_reference = &palette_index;
	short fewest_occupied = k_initial_occupancy_limit;
	short best_seat;
	if (mode != k_mode_for_seat_type_5 && mode != k_spawn_vehicle_only && object_index != NONE)
	{
		// The vehicle palette entry is addressed by byte offset to match the original's code.
		byte *palette_entry = g_scenario->vehicle_palette + *palette_reference * (long)sizeof(s_scenario_palette_entry);
		do
		{
			s_vehicle_record *vehicle = (s_vehicle_record *)((byte *)OBJECT_DATUM_AT(object_index));
			if (*(long *)(palette_entry + (long)offsetof(s_scenario_palette_entry, tag_index)) == vehicle->definition_index)
			{
				// The counter occupies a long slot, but the seat search writes only its low short.
				long occupied = 0;
				long selected_object = NONE;
				short seat = squad_find_available_seat(object_index, mode, &selected_object, (short *)&occupied);
				if (seat != NONE && (short)occupied < fewest_occupied)
				{
					best_seat_owner = selected_object;
					fewest_occupied = (short)occupied;
					best_seat = seat;
					if (!(short)occupied)
						break;
				}
			}
			object_index = vehicle->next_squad_vehicle_index;
		} while (object_index != NONE);
		if (best_seat_owner != NONE)
		{
			*seat_index = best_seat;
			result = best_seat_owner;
		}
	}
	return result;
}

// Tells whether the scenario's seat filters allow this seat of the object.
// NONE allows every seat. Otherwise only the first filter for the object's definition can grant access.
// @retail 0x211830
bool unit_seat_is_allowed(long filter_range, long object_index, long seat_index)
{
	bool result = false;
	// The seat index stays on the stack for the filter's bit test to match the original's code.
	long const *seat_reference = &seat_index;
	long definition_index = object_get(object_index)->tag_index;

	if (filter_range == NONE)
	{
		result = true;
	}
	else
	{
		long first = filter_range & k_seat_filter_first_mask;
		long count = (dword)filter_range >> k_seat_filter_count_shift;
		for (long i = 0; i < count; i++)
		{
			s_seat_filter *filter = &((s_scenario_seat_filters_view *)g_scenario)->seat_filters[first + i];

			if (filter->definition_index == definition_index)
			{
				result = (filter->seats[*seat_reference >> k_seat_filter_word_shift] &
					(1 << (*seat_reference & k_seat_filter_bit_mask))) != 0;
				break;
			}
		}
	}
	return result;
}

// Copies matching seats from the unit and its variant children and returns the number copied.
// Applies the scenario, control and occupancy tests in order and stops when the caller's buffer fills.
// @retail 0x2116f0
long unit_collect_filtered_seats(long unit_index, long filter_range, long seat_type, long occupancy,
	s_object_seat *results, long maximum_count)
{
	long result_count = 0;
	s_object_seat seats[k_unit_seat_search_limit];
	short seat_count = 0;

	unit_collect_seats(unit_index, seats, &seat_count, k_unit_seat_search_limit);
	for (long i = 0; i < seat_count && result_count < maximum_count; i++)
	{
		s_object_seat *seat = &seats[i];
		bool valid;

		// Each seat's owner determines which scenario filter applies.
		if (!unit_seat_is_allowed(filter_range, seat->object_index, seat->seat_index))
			continue;

		// A passenger can neither steer nor control a weapon.
		switch (seat_type)
		{
		case _seat_filter_no_steering:
			valid = !TEST_FIELD_BIT(seat->definition->flags.can_steer);
			break;
		case _seat_filter_weapon:
			valid = TEST_FIELD_BIT(seat->definition->flags.controls_weapon);
			break;
		case _seat_filter_passenger:
			valid = !TEST_FIELD_BIT(seat->definition->flags.can_steer) &&
				!TEST_FIELD_BIT(seat->definition->flags.controls_weapon);
			break;
		case _seat_filter_steering:
			valid = TEST_FIELD_BIT(seat->definition->flags.can_steer);
			break;
		default:
			valid = true;
			break;
		}
		if (!valid)
			continue;

		// Only requests for empty or occupied seats check for riders.
		switch (occupancy)
		{
		case _seat_filter_occupied:
			valid = unit_seat_find_seated_child(seat->object_index, seat->seat_index) != NONE;
			break;
		case _seat_filter_empty:
			valid = unit_seat_find_seated_child(seat->object_index, seat->seat_index) == NONE;
			break;
		default:
			valid = true;
			break;
		}
		if (!valid)
			continue;

		results[result_count] = *seat;
		result_count++;
	}

	return result_count;
}

// Copies the creature's pending launch velocity from the swarm and clears the pending flag.
// Returns false if the swarm does not control the creature or no velocity is waiting.
// @retail 0x211680
bool creature_get_pending_launch_velocity(long object_index, point3f *velocity)
{
	// The velocity output pointer is stored on the stack to match the original's code.
	point3f *const *velocity_reference = &velocity;
	s_creature_datum *creature = (s_creature_datum *)OBJECT_DATUM_AT(object_index);
	bool result = false;
	if (creature->controller_type == _creature_controller_swarm)
		result = swarm_creature_get_pending_velocity(object_index, *velocity_reference);
	return result;
}

// When the animation ends, the swarm can revive the dead biped the creature rides
// and try to give it an actor in the swarm leader's squad.
// The swarm removes the creature even if actor creation fails.
// @retail 0x2116c0
void creature_on_animation_end(long object_index, long active_stance, long current_set)
{
	/* The addresses of the two unused parameters are taken to match the original's code. */
	long const *stance_reference = &active_stance;
	long const *set_reference = &current_set;
	s_creature_datum *creature = (s_creature_datum *)OBJECT_DATUM_AT(object_index);
	if (creature->controller_type == _creature_controller_swarm)
		swarm_creature_convert_parent_unit(object_index);
}
