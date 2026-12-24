// @flags /O2 /arch:SSE /Gr
/* NEW_HUD_UNIT_AND_SEAT.CPP: the first or second entry of two definition blocks
   (new_hud_get_unit_layout, new_hud_get_seat_layout; the file continues past 0x22c000) */

#include "base_definitions.h"

struct s_new_hud_layout_reference
{
	long unknown00;
	long value;
};

struct s_new_hud_layout_block
{
	long count;
	s_new_hud_layout_reference *entries;
};

struct s_new_hud_unit_definition
{
	byte unknown000[0x1a0];
	s_new_hud_layout_block block;
};

struct s_new_hud_seat_definition
{
	byte unknown00[0x7c];
	s_new_hud_layout_block block;
	byte unknown84[0xb0 - 0x84];
};

struct s_new_hud_seat_table
{
	byte unknown000[0x1cc];
	s_new_hud_seat_definition *elements;
};

#define MIN(a, b) ((a) > (b) ? (b) : (a))

PRIVATE inline long block_entry_value_get(s_new_hud_layout_block const *block, char second)
{
	short index = second ? 1 : 0;

	index = (short)MIN(index, block->count - 1);
	if (index < 0)
	{
		return NONE;
	}
	return block->entries[index].value;
}

// Both take the definition first: their one caller (hud_player_status_build) sets the
// definition up before the flag, as retail does.
// @retail 0x22bfc0
long new_hud_get_unit_layout(
	s_new_hud_unit_definition const *definition,
	char second)
{
	return block_entry_value_get(&definition->block, second);
}

// Returns the seat HUD tag, preferring the second entry in multiplayer, or -1 if the list is empty.
// @retail 0x22bff0
long new_hud_get_seat_layout(
	s_new_hud_seat_table const *definition,
	short element_index,
	char second)
{
	s_new_hud_seat_definition const *element = &definition->elements[element_index];
	short index = second ? 1 : 0;

	index = (short)MIN(index, element->block.count - 1);
	if (index < 0)
	{
		return NONE;
	}
	return element->block.entries[index].value;
}
