// @flags /O2 /Gr
/* Find vehicle seats for squad placement and scripts. Start with squad_choose_vehicle_for_seat
   for a squad and unit_collect_filtered_seats for a script.
   Both searches include variant children, the units that the model variant attaches to the vehicle. */

#include "base_definitions.h"
#include "unit_record.h"
#include "scenario_object_placement.h"
#include "unit_object_type.h"
#include "globals.h"
#include "slot_handler.h"
#include "units.h"
#include "unit_seat_filters.h"

// The squad_seat_type in the unit tag says what a squad may put in a seat.
// A squad's placement mode determines which types it accepts. It can accept several types or none.
// Modes 1 and 2 select seat types 1 and 2, but mode 3 selects type 5.
// See k_actor_seat and the modes after it in unit_seat_filters.h for the full mapping.
// Nothing here tells types 1 and 2 apart except their numbers.
enum e_squad_seat_type
{
	_squad_seat_none = 0, // squads never use the seat
	_squad_seat_actor_mode_1 = 1, // for an actor
	_squad_seat_actor_mode_2 = 2, // for an actor
	_squad_seat_zero_rank_vehicle = 3, // carries a vehicle whose ai_hazard_rank is zero (squad_board_transport_vehicles)
	_squad_seat_nonzero_rank_vehicle = 4, // carries a vehicle of any other ai_hazard_rank
	_squad_seat_new_vehicle_actor = 5 // for an actor. The mode that asks for this type always gets a new vehicle.
};

enum
{
	k_seat_filter_first_mask = 0xffff,
	k_seat_filter_count_shift = 16,
	k_seat_filter_word_shift = 5,
	k_seat_filter_bit_mask = 0x1f,
	k_initial_occupancy_limit = 0x7fff
};

// Allows some seats of the units that share a definition. A script names one or more filters of the scenario.
struct s_seat_filter
{
	long definition_index;
	dword seats[1]; // one bit for each seat index, 32 to a word
};
CHECK_SIZE(s_seat_filter, 0x8);

// The one field of the scenario that the tests of a script's filters need, its list of seat filters.
struct s_scenario_seat_filters_view
{
	byte unknown000[0x22c];
	s_seat_filter *seat_filters;
};
CHECK_OFFSET(s_scenario_seat_filters_view, seat_filters, 0x22c);

// Finds the first free seat for the squad placement mode on the unit or its variant children.
// Returns the seat index or NONE and supplies the seat owner on success if requested.
// Searches at most 64 seats. If supplied, occupied_count grows by the number of occupied seats
// in that search, regardless of seat type.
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
				if (seat_definition->squad_seat_type == _squad_seat_zero_rank_vehicle)
					continue;
				if (seat_definition->squad_seat_type == _squad_seat_nonzero_rank_vehicle)
					continue;
				break;
			case k_actor_mode_1:
				if (seat_definition->squad_seat_type != _squad_seat_actor_mode_1)
					continue;
				break;
			case k_actor_mode_2:
				if (seat_definition->squad_seat_type != _squad_seat_actor_mode_2)
					continue;
				break;
			case k_actor_new_vehicle_mode:
				if (seat_definition->squad_seat_type != _squad_seat_new_vehicle_actor)
					continue;
				break;
			case k_carry_zero_rank_vehicle:
				if (seat_definition->squad_seat_type != _squad_seat_zero_rank_vehicle)
					continue;
				break;
			case k_carry_nonzero_rank_vehicle:
				if (seat_definition->squad_seat_type != _squad_seat_nonzero_rank_vehicle)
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

// Finds a free seat for mode in a chain of a squad's vehicles and returns the unit that owns the seat, or NONE.
// object_index is the first vehicle of the chain. Only those of the palette entry's type count.
// The least occupied vehicle wins, the first on a tie.
// The mode for seat type 5 and vehicle-only placement skip the search so the caller can create a new vehicle.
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
	if (mode != k_actor_new_vehicle_mode && mode != k_spawn_vehicle_only && object_index != NONE)
	{
		// The vehicle palette, the scenario's list of vehicle types, is addressed by byte offset to match
		// the original's code.
		s_scenario_palette_entry *palette_entry = (s_scenario_palette_entry *)(g_scenario->vehicle_palette +
			*palette_reference * (long)sizeof(s_scenario_palette_entry));
		do
		{
			s_vehicle_record *vehicle = (s_vehicle_record *)((byte *)OBJECT_DATUM_AT(object_index));
			if (palette_entry->tag_index == vehicle->definition_index)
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
// A filter_range of NONE allows every seat. Otherwise its low word is the index of the first filter and its high
// word the count, and only the first filter for the object's definition can allow the seat.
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

// Copies the seats of the unit and its variant children that pass three tests and returns the number copied.
// The scenario filters must allow the seat, its controls must fit seat_type, and occupancy can ask for a rider
// or none. The enumerators for both are in unit_seat_filters.h. Stops when the caller's buffer fills.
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
