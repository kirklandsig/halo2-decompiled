/* LOCAL_PLAYERS.H: whether a local player slot holds a player (the slots are
   the entries of g_local_player_assignments, globals.h, NONE when empty), as
   camera_modes.cpp and render_frame_views.cpp test it */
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
