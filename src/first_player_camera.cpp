// @flags /O2 /Ob1 /Gr
/* FIRST_PLAYER_CAMERA.CPP: the camera of the first local player.
   Decompiled by lane F: 0x18c3b0 calls it. */

#include "base_definitions.h"
#include "globals.h"
#include "local_cameras.h"

static inline long local_player_first_index(void)
{
	long result = NONE;

	for (long i = 0; i < 4; i++)
	{
		if (g_local_player_assignments->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

// Gets the camera of the first local player, or null without a player or an active camera.
// @retail 0x125360
s_local_camera *local_camera_get_first_player(void)
{
	s_local_camera *result = NULL;

	if (local_player_first_index() != NONE)
	{
		result = local_camera_get(local_player_first_index());
		if (result && !result->active)
		{
			result = NULL;
		}
	}
	return result;
}
