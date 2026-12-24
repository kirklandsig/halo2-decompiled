/* Camera and rendering code use this test to skip empty local player slots.
   An entry of NONE in g_local_player_assignments means the slot has no player. */

#ifndef LOCAL_PLAYERS_H
#define LOCAL_PLAYERS_H

#include "base_definitions.h"
#include "globals.h"

static inline bool local_player_exists(long index)
{
	bool result = false;

	if (index != NONE)
	{
		result = g_local_player_assignments->entries[index] != NONE;
	}
	return result;
}

#endif
