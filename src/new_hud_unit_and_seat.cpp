// @flags /O2 /arch:SSE /Gr
/* Picks the HUD layout that the definition of a unit gives the unit itself or one of its seats. Each has a
   list of layouts. hud_player_status_build asks for the second entry in multiplayer, else for the first. */

#include "base_definitions.h"
#include "new_hud_unit_and_seat.h"

struct s_new_hud_layout_reference
{
	long unknown00;
	long layout_index;
};

struct s_new_hud_layout_block
{
	long count;
	s_new_hud_layout_reference *entries;
};

struct s_new_hud_unit_definition
{
	byte unknown000[0x1a0];
	s_new_hud_layout_block layouts;
};

struct s_new_hud_seat_definition
{
	byte unknown00[0x7c];
	s_new_hud_layout_block layouts;
	byte unknown84[0xb0 - 0x84];
};

struct s_new_hud_seat_table
{
	byte unknown000[0x1cc];
	s_new_hud_seat_definition *seats;
};

#define MIN(a, b) ((a) > (b) ? (b) : (a))

/* The second layout if it is asked for and there is one, else the first. */
PRIVATE inline long new_hud_layout_block_choose(s_new_hud_layout_block const *layouts, char second)
{
	short index = second ? 1 : 0;

	index = (short)MIN(index, layouts->count - 1);
	if (index < 0)
	{
		return NONE;
	}
	return layouts->entries[index].layout_index;
}

// Returns the HUD layout of a unit, preferring the second entry if asked, or -1 if the list is empty.
// @retail 0x22bfc0
long new_hud_get_unit_layout(
	s_new_hud_unit_definition const *definition,
	char second)
{
	return new_hud_layout_block_choose(&definition->layouts, second);
}

// Returns the HUD layout of a seat, preferring the second entry if asked, or -1 if the list is empty.
// @retail 0x22bff0
long new_hud_get_seat_layout(
	s_new_hud_seat_table const *definition,
	short seat_index,
	char second)
{
	s_new_hud_seat_definition const *seat = &definition->seats[seat_index];
	short index = second ? 1 : 0;

	index = (short)MIN(index, seat->layouts.count - 1);
	if (index < 0)
	{
		return NONE;
	}
	return seat->layouts.entries[index].layout_index;
}
