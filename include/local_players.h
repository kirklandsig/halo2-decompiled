/* Camera and rendering code use this test to skip empty local player slots.
   Pass a slot from 0 to 3 or NONE. An entry of NONE in g_local_player_assignments means the slot has no player. */

#ifndef LOCAL_PLAYERS_H
#define LOCAL_PLAYERS_H

#include "base_definitions.h"
#include "globals.h"

static inline bool local_player_exists(long local_player_index)
{
	bool result = false;

	if (local_player_index != NONE)
	{
		result = g_local_player_assignments->players_by_user[local_player_index] != NONE;
	}
	return result;
}

#endif
