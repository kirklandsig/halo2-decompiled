// @flags /O2 /Gr
/* Camera, sound and HUD code use these lookups to find the player assigned to a local user.
   Both accept a slot from 0 to 3 or NONE for a missing slot. */

#include "base_definitions.h"
#include "globals.h"
#include "local_player_lookup.h"

// @retail 0x14ddc0
bool local_player_is_active(long local_player_index)
{
	bool result = false;
	if (local_player_index != NONE)
		result = g_local_player_assignments->players_by_user[local_player_index] != NONE;
	return result;
}

// Returns the index of the player assigned to the local user slot.
// A missing slot and an unassigned slot both give NONE.
// @retail 0x14de70
long player_get_index(long local_player_index)
{
	long result = NONE;
	if (local_player_index != NONE)
		result = g_local_player_assignments->players_by_user[local_player_index];
	return result;
}
