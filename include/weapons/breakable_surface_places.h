/* Whether the tables of breakable surfaces have room for one, as the PC version asks before it uses them. The console
   does not ask. */

#ifndef BREAKABLE_SURFACE_PLACES_H
#define BREAKABLE_SURFACE_PLACES_H

#include "port_differences.h"

#if GAME_BUILD

#include "globals.h"
#include "structure_geometry.h"

/* Checks whether the breakable index fits in the intact bits and the maps from surfaces to network slots.
   Both have 256 entries for the structure itself (NONE) and 8 for each of 1,024 instances.
   A surface outside the tables counts as whole and never breaks.

   The instance entries are consecutive. A breakable_index above 7 selects an entry in a later instance
   if it still fits in the tables. The game uses that entry even for index 255, which marks a face
   that cannot break. */
inline bool breakable_surface_has_place(long instance_index, long breakable_index)
{
	if (breakable_index < 0)
		return false;
	if (instance_index == NONE)
		return breakable_index < s_breakable_surface_slot_tables::k_surface_slot_count;
	return instance_index >= 0 && instance_index < k_structure_instance_limit && breakable_index <
		(k_structure_instance_limit - instance_index) * s_breakable_surface_slot_tables::k_instance_breakable_surface_limit;
}

/* Returns true if the surface can take the next network slot. A slot is the number by which the host tells the
   other machines which surface is broken. The slot number must be below slot_limit.
   An instance can use only its own eight bits, even when breakable_surface_has_place accepts a bit
   in a later instance. */
inline bool breakable_surface_can_have_slot(long instance_index, long breakable_index, long slot_index, long slot_limit)
{
	if (slot_index < slot_limit && breakable_surface_has_place(instance_index, breakable_index) &&
		(instance_index == NONE || breakable_index < s_breakable_surface_slot_tables::k_instance_breakable_surface_limit))
		return true;
	port_game_note("this level has more breakable surfaces than a match keeps in step: a late player sees the rest whole");
	return false;
}

#endif

#endif
