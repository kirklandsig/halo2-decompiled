// @flags /O2 /arch:SSE /Gr
// In multiplayer hud_player_status_build requests the second layout for both unit and seat.
// Each list falls back to its first entry, or NONE if empty.

#include "base_definitions.h"
#include "new_hud_unit_and_seat.h"
#include "tag_links.h"

struct s_new_hud_layout_block
{
	long count;
	s_tag_reference *entries;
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

CHECK_OFFSET(s_new_hud_unit_definition, layouts, 0x1a0);
CHECK_OFFSET(s_new_hud_seat_definition, layouts, 0x7c);
CHECK_SIZE(s_new_hud_seat_definition, 0xb0);
CHECK_OFFSET(s_new_hud_seat_table, seats, 0x1cc);

#define MIN(a, b) ((a) > (b) ? (b) : (a))

PRIVATE inline long new_hud_layout_block_choose(s_new_hud_layout_block const *layouts, char prefer_second)
{
	short index = prefer_second ? 1 : 0;

	index = (short)MIN(index, layouts->count - 1);
	if (index < 0)
	{
		return NONE;
	}
	return layouts->entries[index].tag_index;
}

// @retail 0x22bfc0
long new_hud_get_unit_layout(
	s_new_hud_unit_definition const *definition,
	char prefer_second)
{
	return new_hud_layout_block_choose(&definition->layouts, prefer_second);
}

// @retail 0x22bff0
long new_hud_get_seat_layout(
	s_new_hud_seat_table const *definition,
	short seat_index,
	char prefer_second)
{
	s_new_hud_seat_definition const *seat = &definition->seats[seat_index];
	// Calling the block helper here changes the code for the seat lookup.
	short index = prefer_second ? 1 : 0;

	index = (short)MIN(index, seat->layouts.count - 1);
	if (index < 0)
	{
		return NONE;
	}
	return seat->layouts.entries[index].tag_index;
}
