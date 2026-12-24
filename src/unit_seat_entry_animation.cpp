// @flags /O2 /Gr
/* UNIT_SEAT_ENTRY_ANIMATION.CPP: object queries */

#include "base_definitions.h"
#include "globals.h"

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

// retail's table at g_unit_seat_entry_animation_table
extern const long g_unit_seat_entry_animation_table[5] = { 0x5000049, 0x7000679, 0x700067a, 0x700067b, 0x700067c };

// Checks whether the current unit animation is one of the five seat entry states.
// @retail 0xc7070
bool unit_animation_is_seat_entry(long object_index)
{
	bool found = false;
	byte *object = *(byte **)((byte *)g_object_headers->data + 8 + (object_index & 0xffff) * 12);
	long value = *(long *)(object + *(short *)(object + 0x12a) + 0x7c);
	for (long i = 0; !found && i < 5; i++)
	{
		if (g_unit_seat_entry_animation_table[i] == value)
		{
			found = true;
		}
	}
	return found;
}
