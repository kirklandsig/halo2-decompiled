// @flags /O2 /Gr
#include "string_handles.h"
#include "animation_state.h"
#include "unit_animation_access.h"
#include "object_datum.h"
#include "globals.h"
#include "unit_seat_entry_animation.h"

// Lists the animations for entering a seat and tests whether a unit is playing one.
// unit_choose_seat_entry_animation picks the start nearest the rider.
// The first entry also leads into poses such as taking cover.
extern const long g_unit_seat_entry_animation_table[k_seat_entry_animation_count] =
{
	_animation_enter,
	_animation_seat_entry_1,
	_animation_seat_entry_2,
	_animation_seat_entry_3,
	_animation_seat_entry_4
};

// @retail 0xc7070
bool unit_animation_is_seat_entry(long object_index)
{
	bool found = false;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	long current_set = UNIT_ANIMATION_STATE(object)->current_set;

	for (long i = 0; !found && i < k_seat_entry_animation_count; i++)
	{
		if (g_unit_seat_entry_animation_table[i] == current_set)
		{
			found = true;
		}
	}
	return found;
}
