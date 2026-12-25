// @flags /O2 /Gr
/* The animations with which a unit enters a seat, and the test for whether it plays one of them. */

#include "string_handles.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "unit_seat_entry_animation.h"

struct s_unit_animation_offset_view
{
	byte unknown00[0x12a];
	short index;
	byte unknown12c[0x7c - 0x12c + 0x12c];
};

struct s_seat_entry_object_header
{
	byte unknown00[8];
	byte *object;
};

// The names of the five entry animations. unit_choose_seat_entry_animation takes the one that starts nearest
// to the unit. The first is also the way into poses such as taking cover.
extern const long g_unit_seat_entry_animation_table[5] = { _animation_enter, _animation_seat_entry_1, _animation_seat_entry_2, _animation_seat_entry_3, _animation_seat_entry_4 };

// Tells whether the unit's present animation is one of the five entry animations.
// @retail 0xc7070
bool unit_animation_is_seat_entry(long object_index)
{
	bool found = false;
	s_object_common_datum *object = (s_object_common_datum *)(*(byte **)((byte *)g_object_headers->data + 8 + (object_index & 0xffff) * 12));
	long value = *(long *)((byte *)object + object->animation_state_offset + 0x7c);
	for (long i = 0; !found && i < 5; i++)
	{
		if (g_unit_seat_entry_animation_table[i] == value)
		{
			found = true;
		}
	}
	return found;
}
