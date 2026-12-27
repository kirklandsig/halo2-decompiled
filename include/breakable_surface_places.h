/* Whether the tables of breakable surfaces have room for one, as the PC version asks before it uses them. The console
   does not ask. */

#ifndef BREAKABLE_SURFACE_PLACES_H
#define BREAKABLE_SURFACE_PLACES_H

#include "port_differences.h"

#if GAME_BUILD

#include "globals.h"
#include "structure_geometry.h"

/* Tells whether the instance tables have a place for a surface. The structure itself (NONE) always passes. A surface
   without a place counts as whole and never breaks.

   The tables hold 8 bits for each of 1,024 instances, one instance after the other, and only the combined index is
   checked. So a number above 7 can pass and then names a bit of a later instance, as 255 does for each surface that
   cannot break. The game goes on with that bit. */
inline bool breakable_surface_has_place(long instance_index, long breakable_index)
{
	long const surface_limit = s_breakable_surface_slot_tables::k_instance_breakable_surface_limit;

	return instance_index == NONE ||
		instance_index >= 0 && instance_index * surface_limit + breakable_index < k_structure_instance_limit * surface_limit;
}

/* Tells whether a breakable surface can have the next slot of the ones that a match keeps in step. There are slot_limit,
   and at most 8 for one instance. */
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
