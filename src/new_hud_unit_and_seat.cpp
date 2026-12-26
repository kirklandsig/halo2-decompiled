// @flags /O2 /arch:SSE /Gr
// Picks the HUD layout that a unit's definition gives the unit itself or one of its seats.
// In multiplayer hud_player_status_build requests the second layout for both unit and seat.
// Each list falls back to its first entry, or NONE if empty.

#include "base_definitions.h"
#include "new_hud_unit_and_seat.h"
#include "object_tag_definitions.h"

#define MIN(a, b) ((a) > (b) ? (b) : (a))

PRIVATE inline long new_hud_layout_block_choose(s_tag_array const *layouts, char prefer_second)
{
	short index = prefer_second ? 1 : 0;

	index = (short)MIN(index, layouts->count - 1);
	if (index < 0)
	{
		return NONE;
	}
	return ((s_tag_reference const *)layouts->address)[index].tag_index;
}

// @retail 0x22bfc0
long new_hud_get_unit_layout(
	s_unit_definition const *definition,
	char prefer_second)
{
	return new_hud_layout_block_choose(&definition->unit.new_hud_interfaces, prefer_second);
}

// @retail 0x22bff0
long new_hud_get_seat_layout(
	s_unit_definition const *definition,
	short seat_index,
	char prefer_second)
{
	s_unit_seat_definition const *seat = &((s_unit_seat_definition const *)definition->unit.seats.address)[seat_index];
	// Calling the block helper here changes the code for the seat lookup.
	short index = prefer_second ? 1 : 0;

	index = (short)MIN(index, seat->new_hud_interfaces.count - 1);
	if (index < 0)
	{
		return NONE;
	}
	return ((s_tag_reference const *)seat->new_hud_interfaces.address)[index].tag_index;
}
