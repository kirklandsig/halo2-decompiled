// @flags /O2 /Gr
/* LOCAL_PLAYER_LOOKUP.CPP: the local player table (g_local_player_assignments): whether a local
   player is in use, and its player index */

#include "base_definitions.h"
#include "globals.h"

// Returns whether the local user slot has a player assigned to it.
// @retail 0x14ddc0
bool local_player_is_active(long local_player_index)
{
	bool result = false;
	if (local_player_index != NONE)
		result = g_local_player_assignments->entries[local_player_index] != NONE;
	return result;
}

// Returns the player index for the local user slot, or -1 for a missing or unassigned slot.
// @retail 0x14de70
long player_get_index(long local_player_index)
{
	long result = NONE;
	if (local_player_index != NONE)
		result = g_local_player_assignments->entries[local_player_index];
	return result;
}
