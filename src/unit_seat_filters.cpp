// @flags /O2 /Gr
/* Finds seats in vehicles: by kind when a squad is placed, and through the seat filters of the scenario for
   scripts. The last two functions pass a creature's events on to its swarm. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "units.h"

/* a seat filter of the scenario: an object definition and a bit for each of its seats that is allowed */
struct s_seat_filter
{
	long definition_index;
	dword seats[1];
};

struct s_scenario_seat_filters_view
{
	byte unknown000[0x22c];
	s_seat_filter *seat_filters;
};

/* the type of a seat definition, 0 for none */
struct s_seat_definition_type_view
{
	byte unknown000[0x3c];
	short type;
};

// Searches up to 64 seats on the unit and its variant children. Mode 0 excludes types 0, 3 and 4.
// Modes 1 through 5 require types 1, 2, 5, 3 and 4 respectively. Other modes find nothing.
// Returns the first free seat index or NONE. If supplied, selected_object gets the owner on success.
// @retail 0x200ee0
short squad_find_available_seat(long object_index, short mode, long *selected_object, short *occupied_count)
{
	// These addresses are taken to match the original's code.
	(void)&mode;
	(void)&selected_object;
	(void)&occupied_count;
	s_object_seat seats[64];
	short selected_seat = NONE;
	short count = 0;
	unit_collect_seats(object_index, seats, &count, 64);
	for (short i = 0; i < count; i++)
	{
		s_object_seat *seat = &seats[i];
		long unit_index = seat->object_index;
		word seat_index = seat->seat_index;
		if (unit_seat_find_seated_child(unit_index, (short)seat_index) != NONE)
		{
			// Count all occupied seats, even those of other types or after the first match.
			if (occupied_count)
				(*occupied_count)++;
		}
		else if (selected_seat == NONE)
		{
			s_seat_definition_type_view *seat_definition = (s_seat_definition_type_view *)seat->definition;
			if (!seat_definition->type)
				continue;
			switch (mode)
			{
			case 0:
				if (seat_definition->type == 3) continue;
				if (seat_definition->type == 4) continue;
				break;
			case 1:
				if (seat_definition->type != 1) continue;
				break;
			case 2:
				if (seat_definition->type != 2) continue;
				break;
			case 3:
				if (seat_definition->type != 5) continue;
				break;
			case 4:
				if (seat_definition->type != 3) continue;
				break;
			case 5:
				if (seat_definition->type != 4) continue;
				break;
			case 6:
			case 7:
				/* only typeless seats, which the test above already skipped */
				if (seat_definition->type != 0) continue;
				break;
			default:
				continue;
			}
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
// The fewest occupied seats wins, with ties going to the first vehicle. Returns the seat owner or NONE.
// Modes 3 and 6 skip the search. Mode 7 also returns NONE because typeless seats are skipped.
// @retail 0x201010
long squad_choose_vehicle_for_seat(long object_index, short type_index, short mode, short *seat_index)
{
	// These addresses are taken to match the original's code.
	(void)&type_index;
	(void)&mode;
	(void)&seat_index;
	long result = NONE;
	long selected = NONE;
	short const *type_reference = &type_index;
	short minimum = 0x7fff;
	short best_seat;
	if (mode != 3 && mode != 6 && object_index != NONE)
	{
		byte *definition = *(byte **)((byte *)g_scenario + 0x7c) + *type_reference * 0x28;
		do
		{
			byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
			if (*(long *)(definition + 4) == *(long *)object)
			{
				long occupied = 0;
				long selected_object = NONE;
				short seat = squad_find_available_seat(object_index, mode, &selected_object, (short *)&occupied);
				if (seat != NONE && (short)occupied < minimum)
				{
					selected = selected_object;
					minimum = (short)occupied;
					best_seat = seat;
					if (!(short)occupied)
						break;
				}
			}
			object_index = *(long *)(object + 0x3a4);
		} while (object_index != NONE);
		if (selected != NONE)
		{
			*seat_index = best_seat;
			result = selected;
		}
	}
	return result;
}

// Tells whether a seat filter allows a seat of an object. filter_range has the index of the first filter in
// its low word and their number in its high word; NONE allows every seat. The first filter for the object's
// definition decides, and without one the seat is not allowed.
// @retail 0x211830
bool unit_seat_is_allowed(long filter_range, long object_index, long seat_index)
{
	bool result = false;
	long const *seat_reference = &seat_index;
	long definition_index = object_get(object_index)->tag_index;

	if (filter_range == NONE)
	{
		result = true;
	}
	else
	{
		long first = filter_range & 0xffff;
		long count = (dword)filter_range >> 16;
		for (long i = 0; i < count; i++)
		{
			s_seat_filter *filter = &((s_scenario_seat_filters_view *)g_scenario)->seat_filters[first + i];

			if (filter->definition_index == definition_index)
			{
				result = (filter->seats[*seat_reference >> 5] & (1 << (*seat_reference & 0x1f))) != 0;
				break;
			}
		}
	}
	return result;
}

// Returns the number of allowed seats copied from up to 64 seats on the unit and its variant children.
// seat_type 0 excludes steering seats, 1 requires weapon control, 2 excludes both and 3 requires steering.
// occupancy 1 requires a rider and 2 requires an empty seat. Other values leave each test unrestricted.
// @retail 0x2116f0
long unit_collect_filtered_seats(long unit_index, long filter_range, long seat_type, long occupancy, s_object_seat *results, long maximum_count)
{
	long result_count = 0;
	s_object_seat seats[64];
	short seat_count = 0;

	unit_collect_seats(unit_index, seats, &seat_count, 64);
	for (long i = 0; i < seat_count && result_count < maximum_count; i++)
	{
		s_object_seat *seat = &seats[i];
		bool valid;

		if (!unit_seat_is_allowed(filter_range, seat->object_index, seat->seat_index))
			continue;

		switch (seat_type)
		{
		case 0:
			valid = !TEST_FIELD_BIT(seat->definition->flags.can_steer);
			break;
		case 1:
			valid = TEST_FIELD_BIT(seat->definition->flags.controls_weapon);
			break;
		case 2:
			valid = !TEST_FIELD_BIT(seat->definition->flags.can_steer) && !TEST_FIELD_BIT(seat->definition->flags.controls_weapon);
			break;
		case 3:
			valid = TEST_FIELD_BIT(seat->definition->flags.can_steer);
			break;
		default:
			valid = true;
			break;
		}
		if (!valid)
			continue;

		switch (occupancy)
		{
		case 1:
			valid = unit_seat_find_seated_child(seat->object_index, seat->seat_index) != NONE;
			break;
		case 2:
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


bool swarm_creature_get_pending_velocity(long object_index, point3f *position);

// For control type 0 at +0x134, copies the swarm's pending launch velocity to position and clears
// the pending flag. Returns false for other control types or if no velocity is waiting.
// @retail 0x211680
bool creature_get_pending_launch_velocity(long object_index, point3f *position)
{
    point3f *const *position_reference = &position;
    byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
    bool result = false;
    if (!*(long *)(object + 0x134))
        result = swarm_creature_get_pending_velocity(object_index, *position_reference);
    return result;
}

void __stdcall swarm_creature_convert_parent_unit(long object_index);

/* Called when an animation that was asked of a creature has ended. If a swarm controls the creature, the
   unit that it rides may now become an actor (swarm_creature_convert_parent_unit). The stance and the set of
   the animation are not used. */
// @retail 0x2116c0
void creature_on_animation_end(long object_index, long active_stance, long current_set)
{
    /* The addresses of the two unused parameters are taken to match the original's code. */
    long const *arg_1_reference = &active_stance;
    long const *arg_2_reference = &current_set;
    byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
    if (!*(long *)(object + 0x134))
        swarm_creature_convert_parent_unit(object_index);
}
